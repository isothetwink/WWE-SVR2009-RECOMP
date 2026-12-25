// Build with cl /EHsc /std:c++20 /I<SDK>/include cpu_test.cpp
#include <cassert>
#include <fstream>
#include <rex/net/svr_cpu.h>
#include <rex/net/svr_load.h>
using rex::lan::CpuSeats;
using C = CpuSeats;
struct Memory {
  std::vector<uint8_t> globals = std::vector<uint8_t>(0x560000);
  std::array<uint8_t, 16000> seats{};
  std::array<uint8_t, 0x5000> fighters{};
  std::array<uint8_t, 1024> match{};
  std::array<uint8_t, 2048> sync{};
  std::array<uint8_t, 1024> stage{}; // Entrance objects and pads.
  uint8_t *TranslateVirtual(uint32_t a) {
    if (a >= 0xa1000000 && a < 0xa1005000)
      return fighters.data() + a - 0xa1000000;
    if (a >= 0xabf7d200 && a < 0xabf7d200 + 2048) return sync.data() + a - 0xabf7d200;
    if (a >= 0xb0200000 && a < 0xb0200000 + 1024) return stage.data() + a - 0xb0200000;
    if (a == 0xabf78520)
      return seats.data();
    if (a == 0xb03050c0 + 364)
      return match.data();
    assert(a >= 0x827a0000 && a < 0x82d00000);
    return globals.data() + a - 0x827a0000;
  }
  void load(int argc, char **argv) {
    if (argc == 3) {
      std::ifstream g(argv[1], std::ios::binary), l(argv[2], std::ios::binary);
      assert(g.read((char *)globals.data(), globals.size()));
      l.seekg(0x108520);
      assert(l.read((char *)seats.data(), seats.size()));
      return;
    }
    C::write(TranslateVirtual(0x82c6a338), 0xabf78520);
    C::write(TranslateVirtual(0x82c6a360), 0xb03050c0);
    C::write(TranslateVirtual(0x82856abc), 0x82856ac0);
    for (uint8_t id : C::roster) {
      TranslateVirtual(0x827cd428)[id] = id - 70;
      auto *p = TranslateVirtual(0x82856ac0 + 248 * (id - 70));
      p[33] = id;
      p[34] = 'W';
      auto *m = TranslateVirtual(0x828393e8 + 624 * (id - 70));
      for (unsigned k = 0; k < 624; ++k)
        m[k] = uint8_t(1 + (id * 7 + k * 13) % 255);
    }
    auto *table = seats.data();
    C::write(table + 8, 1);
    C::write(table + 12, 4);
    C::write(table + 28, 10);
    for (unsigned i = 0; i < 4; ++i) {
      auto *s = C::seat(table, i);
      C::clear(s);
      C::write(s + 40, 0x82027f84);
    }
    auto *p1 = C::seat(table, 0);
    C::write(p1, 10);
    C::write(p1 + 8, 0);
    C::write(p1 + 12, 0);
    C::write(p1 + 304, 102);
  }
};
struct Link {
  bool control_linked = true;
  uint32_t virtual_ip = 42;
};
struct Net {
  std::array<Link, 1> SnapshotConnections() { return {}; }
  std::array<uint8_t, 20> data{};
  void SendDatagram(uint32_t, unsigned, unsigned, const uint8_t *bytes,
                    unsigned n) {
    assert(n == 20);
    std::memcpy(data.data(), bytes, n);
  }
};
// A CPU seat must hold exactly what the game loads for that wrestler: its
// profile, then its moveset. Everything after that stays as the game left it.
void checkWrestler(Memory &m, const Memory &before, unsigned i) {
  auto *s = C::seat(m.seats.data(), i);
  const auto id = C::read(s + 304);
  const unsigned at = m.TranslateVirtual(0x827cd428)[id];
  assert(!memcmp(s + 320, m.TranslateVirtual(0x82856ac0 + 248 * at), 248));
  assert(!memcmp(s + 568, m.TranslateVirtual(0x828393e8 + 624 * at), 624));
  assert(C::read(s + 568));
  assert(!memcmp(s + 1192, before.seats.data() + (s + 1192 - m.seats.data()),
                 C::stride - 1192));
}
// Any player may skip any entrance. The model of the game's side is
// sub_8254A010: message 0x2000 sets the flag for that entrance on every console.
void checkSkips() {
  uint8_t session[60]{1, 2, 3, 4, 5, 6, 7, 8, 10, 77, 255, 175};
  const uint32_t manager = 0xb0200000, entrance = 0xb0200100, local = 0xb0200200,
                 holder = 0xb0200300, pad = 0xb0200380;
  auto setup = [&](Memory &m, unsigned players, unsigned scene, unsigned player) {
    auto put = [&](uint32_t a, uint32_t v) { C::write(m.TranslateVirtual(a), v); };
    put(0x82c69d5c, manager);
    put(manager + 64, 3);
    put(manager + 68, entrance);
    put(entrance + 28, 0);
    put(0x82839388, 1);
    put(0x82839304, 7);
    put(0x82c6a334, 0xabf7d200);
    put(0x82c69d94, scene);
    put(0xabf7d200 + 1396, players);
    put(0xabf7d200 + 1972, 0);
    for (unsigned i = 0; i < scene; ++i) {
      put(0xabf7d200 + 240 + 24 * i, 1);
      put(0xabf7d200 + 244 + 24 * i, 3);
    }
    put(0xabf7d200 + 240 + 24 * scene, 0);
    put(0xabf7d200 + 244 + 24 * scene, 3);
    put(0x828393c4, local);
    put(local, player);
    for (unsigned i = 0; i < 4; ++i) put(0x828378f0 + 4 * i, holder + 4 * i);
    for (unsigned i = 0; i < 4; ++i) put(holder + 4 * i, pad + 16 * i);
    put(0x827c7170, 0x40);
  };
  auto press = [&](Memory &m, unsigned player, uint32_t buttons) {
    C::write(m.TranslateVirtual(pad + 16 * player + 12), buttons);
  };
  auto deliver = [](Memory &m, C::Skip s) {
    C::write(m.TranslateVirtual(s.sync + 240 + 24 * s.scene), 1);
  };
  unsigned skipped = 0;
  for (unsigned players = 2; players <= 4; ++players)
    for (unsigned scene = 0; scene < players; ++scene)
      for (unsigned who = 0; who < players; ++who)
        for (uint32_t button : {0x100u, 0x40u}) {
          // One console per player. Whoever presses, all must end up equal.
          std::array<Memory, 4> m;
          std::array<C, 4> side;
          for (unsigned i = 0; i < players; ++i) {
            setup(m[i], players, scene, i);
            side[i].reset(session, players, i == 0);
            side[i].start();
            assert(!side[i].entranceSkip(m[i]));
          }
          press(m[who], who, button);
          auto s = side[who].entranceSkip(m[who]);
          assert(s && s.sync == 0xabf7d200 && s.scene == scene);
          assert(!side[who].entranceSkip(m[who])); // Sent once per press.
          for (unsigned i = 0; i < players; ++i) {
            assert(i == who || !side[i].entranceSkip(m[i]));
            deliver(m[i], s);
          }
          for (unsigned i = 1; i < players; ++i) assert(m[i].sync == m[0].sync);
          for (unsigned i = 0; i < players; ++i) {
            side[i].nextSkip = {};
            press(m[i], i, button);
            assert(!side[i].entranceSkip(m[i])); // Already ending.
          }
          ++skipped;
        }
  // A press must do nothing in every other state.
  using Change = void (*)(Memory &);
#define PUT(a, v) [](Memory &m) { C::write(m.TranslateVirtual(a), v); }
  const Change blocked[] = {
      PUT(0x82c69d5c, 0),                // The match itself.
      PUT(0xb0200000 + 64, 1),           // Entrance still loading here.
      PUT(0xb0200000 + 64, 2),           // Waiting for every console.
      PUT(0xb0200000 + 64, 4),           // Entrance being cleaned up.
      PUT(0xb0200000 + 68, 0),           // No entrance.
      PUT(0xb0200100 + 28, 1),           // Ended already.
      PUT(0x82839388, 0),                // Offline.
      PUT(0x82839304, 4),                // Attract mode.
      PUT(0x82c6a334, 0),                // No online match.
      PUT(0x82c69d94, 4),                // Out of range.
      PUT(0xabf7d200 + 244 + 24, 2),     // Another console still loading.
      PUT(0xabf7d200 + 240 + 24, 1),     // Skipped by someone else.
      PUT(0x828393c4, 0),                // No local player.
      PUT(0xb0200200, 9),                // Spectator or bad slot.
      PUT(0xb0200380 + 16 + 12, 0x80),   // A different button.
  };
#undef PUT
  for (auto change : blocked) {
    Memory m;
    C side;
    setup(m, 4, 1, 1);
    press(m, 1, 0x100);
    side.reset(session, 4, false);
    side.start();
    change(m);
    assert(!side.entranceSkip(m));
  }
  Memory m;
  setup(m, 4, 1, 1);
  press(m, 1, 0x100);
  C closed;
  assert(!closed.entranceSkip(m)); // No session.
  closed.reset(session, 4, false);
  bool other = true;
  std::thread([&] { other = bool(closed.entranceSkip(m)); }).join();
  assert(!other);                  // Only the game's own thread.
  closed.nextSkip = {};
  assert(closed.entranceSkip(m));
  printf("PASS %u entrance skips by any player, %zu states where a press does nothing\n", skipped,
         std::size(blocked) + 2);
}
// The faster loader must give up when frames slip and always hand back 12 ms.
void checkLoad() {
  using P = rex::lan::LoadPacer;
  using std::chrono::milliseconds;
  auto now = P::Clock::now();
  P::Result r;
  auto run = [&](P &p, unsigned count, unsigned gap, unsigned every, unsigned slow) {
    std::vector<int> set;
    for (unsigned i = 1; i <= count; ++i) {
      now += milliseconds(every && i % every == 0 ? slow : gap);
      if (int v = p.frame(now)) set.push_back(v);
    }
    return set;
  };
  P smooth;
  assert(!smooth.frame(now) && !smooth.end(now, r) && !smooth.expired(now));
  assert(smooth.begin("12", now) == 14);
  assert(!smooth.begin("14", now)); // A second register changes nothing.
  assert(run(smooth, 400, 17, 0, 0).empty());
  assert(smooth.end(now, r) && r.slice == 14 && r.frames == 400 && !r.slow);
  assert(!smooth.end(now, r) && !smooth.frame(now));
  P bumpy; // A rare slow frame is normal while loading.
  bumpy.begin("12", now);
  assert(run(bumpy, 200, 17, 10, 40).empty());
  P slow; // Misses every other frame: 14, 13, 12 and never lower.
  slow.begin("12", now);
  assert((run(slow, 400, 17, 2, 33) == std::vector<int>{13, 12}));
  assert(slow.end(now, r) && r.slice == 12 && r.slow == 200);
  for (auto own : {"0", "8", "13", "15", ""}) { // The player's own choice stays.
    P p;
    assert(!p.begin(own, now) && run(p, 100, 40, 0, 0).empty());
    assert(p.end(now, r) && !r.slice);
  }
  P stuck;
  stuck.begin("12", now);
  assert(!stuck.expired(now + milliseconds(29000)) && stuck.expired(now + milliseconds(31000)));
  Memory m;
  assert(!C::entranceRunning(m));
  C::write(m.TranslateVirtual(0x82c69d5c), 0xb0200000);
  assert(!C::entranceRunning(m));
  C::write(m.TranslateVirtual(0xb0200000 + 64), 2);
  assert(!C::entranceRunning(m)); // Still loading.
  C::write(m.TranslateVirtual(0xb0200000 + 64), 3);
  assert(C::entranceRunning(m));
  puts("PASS online loader speeds up, backs off on slow frames and restores the setting");
}
void testCellTargets() {
  Memory m;
  C side;
  auto* table = m.seats.data();
  auto* cpu = C::seat(table, 1);
  side.applied[1] = 102;
  C::write(cpu + 8, 0x43505501);
  C::write(cpu + 304, 102);
  std::memcpy(cpu + 16, "CPU ", 4);
  auto fighter = [&](unsigned i) { return m.fighters.data() + i * 4096; };
  auto addr = [](unsigned i) { return 0xa1000000u + i * 4096; };
  for (unsigned i = 0; i < 4; ++i) {
    auto* f = fighter(i);
    C::write(m.TranslateVirtual(0x828377cc + i * 4), addr(i));
    C::write(f + 624, i);
    C::write(f + 792, i % 2);
    C::write(f + 272, addr(i) + 256);
    C::write(f + 1884, addr(i) + 2048);
    C::write(f + 2048 + 108, addr(i) + 2200);
    C::write(f + 2048 + 128, addr(i) + 2204);
    C::write(f + 2204, addr(i) + 2304);
    C::write(f + 2304 + 72, addr(i));
    C::write(f + 1576, addr(0));
    C::write(f + 2304 + 92, addr(0));
  }
  auto* rules = m.TranslateVirtual(0x82838318);
  fighter(0)[410] = 10;
  auto original = m.fighters;
  auto poll = [&] { side.preferCellOpponents(m, table, 4); };
  poll();
  assert(original == m.fighters);
  rules[20] = 1;
  poll();
  assert(C::read(fighter(1) + 1572) == 2 && C::read(fighter(1) + 1576) == addr(2));
  assert(C::read(fighter(1) + 2304 + 92) == addr(2));
  for (unsigned i : {0u, 2u, 3u})
    assert(!memcmp(fighter(i), original.data() + i * 4096, 4096));
  auto stable = m.fighters;
  poll();
  assert(m.fighters == stable);
  m.fighters = original;
  fighter(2)[410] = 10;
  poll();
  assert(C::read(fighter(1) + 1572) == 0); // All opponents on roof, teammate inside.
  m.fighters = original;
  fighter(0)[410] = 1;
  C::write(fighter(0) + 256, 0x42480000); // outside the door
  poll();
  assert(C::read(fighter(1) + 1572) == 2);
  m.fighters = original;
  C::write(fighter(1) + 256, 0x42280000); // in doorway
  poll();
  assert(C::read(fighter(1) + 1572) == 0);
  m.fighters = original;
  C::write(fighter(2) + 2200, 2);
  poll();
  assert(C::read(fighter(1) + 1572) == 0);
  m.fighters = original;
  fighter(1)[410] = fighter(2)[410] = 10;
  fighter(0)[410] = 0;
  poll();
  assert(C::read(fighter(1) + 1572) == 2);
  C host, guest;
  uint8_t session[12]{1,2,3,4,5,6,7,8,10,77,255,175};
  host.reset(session,4,true);
  guest.reset(session,4,false);
  C::write(m.sync.data()+1396,4);
  for(unsigned i=0;i<4;++i) C::write(m.sync.data()+60*i+4,i);
  auto take = [&](C& c,unsigned frame) { c.sample(m,table,m.sync.data(),4,frame); };
  take(host,60);
  take(guest,60);
  take(guest,120);
  auto send = [&](unsigned from) { guest.receive(from,host.outgoing.data(),80); };
  send(42);
  assert(!guest.takeReport().frame);
  host.outgoing[4]^=1;
  send(0x0a4dffaf);
  assert(!guest.takeReport().frame);
  host.outgoing[4]^=1;
  send(0x0a4dffaf);
  auto check=guest.takeReport();
  assert(check.frame==60 && !check.input && !check.position && !check.action && !check.roster);
  C::write(fighter(1)+192,33);
  C::write(fighter(2)+256,1);
  C::write(m.sync.data()+52,1);
  C::write(C::seat(table,3)+304,101);
  take(host,120);
  send(0x0a4dffaf);
  check=guest.takeReport();
  assert(check.frame==120 && check.input==1 && check.position==4 && check.action==2 && check.roster==8);
  take(host,180);
  send(0x0a4dffaf);
  take(guest,180);
  assert(guest.takeReport().frame==180);
  puts("PASS matched network frames, early and late reports, cross-session rejection, per-slot differences");
  puts("PASS cell door and roof targeting, Steel Cage exclusion, teammate and human guards");
}

int main(int argc, char **argv) {
  testCellTargets();
  checkSkips();
  checkLoad();
  Memory initial;
  initial.load(argc, argv);
  if (argc == 3) {
    // The game filled P1 itself, so P1 proves the table address and layout.
    checkWrestler(initial, initial, 0);
    puts("PASS real player seat matches the game's profile and moveset tables");
  }
  Memory h = initial, g = initial;
  uint8_t session[60]{1, 2, 3, 4, 5, 6, 7, 8, 10, 77, 255, 175};
  C host, guest;
  host.reset(session, 4, true);
  guest.reset(session, 4, false);
  host.tick(h);
  guest.tick(g);
  assert(host.snapshot().editable && host.snapshot().occupied[0]);
  host.request(0, true);
  guest.request(1, true);
  assert(host.tick(h) == -1 && guest.tick(g) == -1);
  assert(h.seats == initial.seats && g.seats == initial.seats);
  for (int k = 0; k < 100; ++k) {
    host.request(2, true);
    assert(host.tick(h) == 1);
    auto first = host.snapshot().picks[2];
    assert(first != 102 && C::valid(first) && host.open(3) == 2);
    host.request(2, true);
    host.tick(h);
    assert(host.snapshot().picks[2] != first);
    host.request(2, false);
    assert(host.tick(h) == 0 && C::read(h.seats.data() + 8) == 1);
    assert(C::read(C::seat(h.seats.data(), 2)) == 0);
    for (unsigned k = 320; k < 1192; ++k)
      assert(!C::seat(h.seats.data(), 2)[k]);
  }
  host.request(1, true);
  host.request(2, true);
  host.request(3, true);
  assert(host.tick(h) == 3 && host.open(3) == 0);
  Net net;
  host.broadcast(net);
  auto sync = [&](uint32_t ip) {
    guest.receive(ip, net.data.data(), 20);
    guest.tick(g);
  };
  sync(42);
  assert(!C::count(guest.snapshot().picks));
  net.data[4] ^= 1;
  sync(0x0a4dffaf);
  assert(!C::count(guest.snapshot().picks));
  net.data[4] ^= 1;
  sync(0x0a4dffaf);
  assert(h.seats == g.seats && C::read(h.seats.data() + 8) == 4);
  assert(!memcmp(C::seat(h.seats.data(), 0), C::seat(initial.seats.data(), 0),
                 C::stride));
  auto v = host.snapshot();
  for (unsigned i = 1; i < 4; ++i) {
    auto *s = C::seat(h.seats.data(), i);
    assert(C::read(s) == 13 && C::read(s + 304) == v.picks[i] &&
           s[353] == v.picks[i]);
    checkWrestler(h, initial, i);
    checkWrestler(g, initial, i);
    for (unsigned j = 1; j < i; ++j)
      assert(v.picks[i] != v.picks[j]);
    C::write(h.match.data() + 88 * i + 40, v.picks[i]);
    printf("P%u CPU %s\n", i + 1, v.names[i].c_str());
  }
  host.start();
  host.tick(h);
  assert(!host.snapshot().editable && h.match[8] == 0);
  for (unsigned i = 1; i < 4; ++i)
    assert(h.match[88 * i + 8] == 1);
  host.reset();
  assert(!host.snapshot().capacity);
  h = initial;
  host.reset(session, 4, true);
  host.tick(h);
  host.request(2, true);
  auto *p3 = C::seat(h.seats.data(), 2);
  C::write(p3, 5);
  C::write(p3 + 8, 1);
  C::write(p3 + 12, 2);
  C::write(h.seats.data() + 8, 2);
  host.tick(h);
  assert(host.snapshot().occupied[2] && !host.snapshot().picks[2]);
  host.request(3, true);
  assert(host.tick(h) == 1 && host.open(2) == 1);
  assert(C::read(p3 + 8) == 1 && C::read(p3) == 5);
  h = initial;
  C::write(h.seats.data() + 12, 2);
  host.reset(session, 2, true);
  host.tick(h);
  host.request(1, true);
  assert(host.tick(h) == 1 && host.open(1) == 0);
  assert(C::read(h.seats.data() + 8) == 2);
  host.start();
  C::write(h.TranslateVirtual(0x82c6a334), 0xabf7d200);
  C::write(h.seats.data() + 28, 16);
  C::write(h.seats.data() + 32, 0);
  auto *row = h.sync.data();
  C::write(row + 1396, 2);
  C::write(row + 60, 1);
  C::write(row + 68, ~0u);
  C::write(row + 64, ~0u);
  C::write(row + 244, 2);
  host.tick(h);
  assert(C::read(row + 252) == 0);
  C::write(row + 248, 1);
  C::write(row + 68, 0);
  C::write(row + 64, 1); // A real peer now owns this entry.
  host.tick(h);
  assert(C::read(row + 252) == 0);
  C::write(row + 64, ~0u);
  C::write(row + 68, ~0u);
  C::write(row + 244, 1);
  host.tick(h);
  assert(C::read(row + 252) == 0);
  C::write(row + 244, 2);
  auto expected = h.sync;
  C::write(expected.data() + 64, 1);
  C::write(expected.data() + 252, 1);
  host.tick(h);
  assert(h.sync == expected);
  // Host P1 and guest P3, CPU P2 and P4. Both machines must clear
  // the same barrier even though the guest uses network row 1.
  h = initial;
  C::write(h.TranslateVirtual(0x82c6a334), 0xabf7d200);
  C::write(h.seats.data() + 8, 2);
  p3 = C::seat(h.seats.data(), 2);
  C::write(p3, 13);
  C::write(p3 + 8, 1);
  C::write(p3 + 12, 2);
  C::write(p3 + 304, 111);
  g = h;
  C::write(g.seats.data() + 32, 2);
  host.reset(session, 4, true);
  guest.reset(session, 4, false);
  host.tick(h);
  host.request(1, true);
  host.request(3, true);
  assert(host.tick(h) == 2);
  host.broadcast(net);
  sync(0x0a4dffaf);
  assert(host.snapshot().picks == guest.snapshot().picks);
  const auto oldPacket = net.data;
  const auto oldPick = guest.snapshot().picks[1];
  const auto previousNotice = guest.snapshot().showUntil;
  host.request(1, true);
  host.tick(h);
  host.broadcast(net);
  sync(0x0a4dffaf);
  auto reroll = guest.snapshot();
  assert(oldPick != reroll.picks[1] && host.snapshot().picks == reroll.picks);
  assert(!reroll.names[1].empty() && host.snapshot().names == reroll.names);
  assert(reroll.showUntil >= previousNotice && reroll.showUntil > std::chrono::steady_clock::now());
  assert(C::read(C::seat(g.seats.data(), 1) + 304) == reroll.picks[1]);
  net.data = oldPacket;
  sync(0x0a4dffaf);
  assert(guest.snapshot().picks == reroll.picks);
  puts("PASS guest reroll, notice and stale packet rejection");
  auto mixed = [](C &side, Memory &m, unsigned local) {
    side.start();
    C::write(m.seats.data() + 28, 16);
    auto *r = m.sync.data();
    C::write(r + 1396, 4);
    C::write(r + 244, 2);
    for (unsigned i = 0; i < 4; ++i) {
      C::write(r + 60 * i, i);
      C::write(r + 60 * i + 8, i < 2 ? 0u : ~0u);
      C::write(r + 60 * i + 4, i < 2 ? 2 * i : ~0u);
    }
    C::write(r + 248 + 4 * local, 1);
    auto pending = m.sync;
    side.tick(m);
    assert(m.sync == pending);
    C::write(r + 248 + 4 * (1 - local), 1);
    C::write(r + 64, 0);
    pending = m.sync;
    side.tick(m);
    assert(m.sync == pending);
    C::write(r + 64, 2);
    C::write(r + 128, 0);
    pending = m.sync;
    side.tick(m);
    assert(m.sync == pending);
    C::write(r + 128, ~0u);
    auto done = m.sync;
    C::write(done.data() + 124, 1);
    C::write(done.data() + 184, 3);
    C::write(done.data() + 256, 1);
    C::write(done.data() + 260, 1);
    side.tick(m);
    assert(m.sync == done);
    // Replay the post-entrance wait and each subsequent row. The
    // completed rows and bytes outside the four rows must stay intact.
    C::write(r + 244 + 4 * 24, 2);
    C::write(r + 248 + 4 * 24, 1);
    C::write(r + 252 + 4 * 24, 1);
    for (unsigned row = 1; row < 4; ++row) {
      const auto off = 244 + 24 * row;
      C::write(r + off - 24, 3);
      C::write(r + off, 2);
      C::write(r + off + 4 + 4 * local, 1);
      pending = m.sync;
      side.tick(m);
      assert(m.sync == pending);
      C::write(r + off + 4 + 4 * (1 - local), 1);
      done = m.sync;
      C::write(done.data() + off + 12, 1);
      C::write(done.data() + off + 16, 1);
      side.tick(m);
      assert(m.sync == done);
    }
    for (unsigned stage : {2u, 4u}) {
      C::write(r + 1972, stage);
      unsigned off = stage == 2 ? 36 : 40;
      C::write(r + off + 60 * local, 1);
      pending = m.sync;
      side.tick(m);
      assert(m.sync == pending);
      C::write(r + off + 60 * (1 - local), 1);
      done = m.sync;
      C::write(done.data() + off + 120, 1);
      C::write(done.data() + off + 180, 1);
      side.tick(m);
      assert(m.sync == done);
    }
    unsigned seen = 0;
    for (unsigned i = 0; i < 4; ++i) {
      unsigned slot = C::read(r + 60 * i + 4);
      assert(slot < 4);
      seen |= 1u << slot;
    }
    assert(seen == 15);
    puts("PASS post-entrance checks 2 and 4");
  };
  mixed(host, h, 0);
  mixed(guest, g, 1);
  unsigned cases = 0;
  for (unsigned n = 2; n <= 4; ++n) {
    for (unsigned mask = 1; mask < (1u << n) - 1; ++mask) {
      C side;
      auto seats = initial.seats;
      std::array<unsigned, 4> slots{0, 1, 2, 3};
      for (unsigned i = 0; i < n; ++i) {
        if (!(mask & (1u << i))) continue;
        auto *s = C::seat(seats.data(), i);
        side.applied[i] = C::roster[i];
        C::write(s + 8, 0x43505500u + i);
        C::write(s + 12, i);
        C::write(s + 304, side.applied[i]);
        std::memcpy(s + 16, "CPU ", 4);
      }
      do {
        std::array<uint8_t, 2048> data{};
        auto *r = data.data();
        C::write(r + 1396, n);
        C::write(r + 1972, 2);
        for (unsigned i = 0; i < n; ++i) {
          bool cpu = (mask & (1u << slots[i])) != 0;
          C::write(r + 60 * i, i);
          C::write(r + 60 * i + 4, cpu ? ~0u : slots[i]);
          C::write(r + 60 * i + 8, cpu ? ~0u : 0);
          C::write(r + 60 * i + 36, cpu ? 0 : 1);
        }
        side.acknowledgeCpus(seats.data(), r, n);
        unsigned seen = 0;
        for (unsigned i = 0; i < n; ++i) {
          unsigned slot = C::read(r + 60 * i + 4);
          assert(slot < n && C::read(r + 60 * i + 36) == 1);
          if (!(mask & (1u << slots[i]))) assert(slot == slots[i]);
          seen |= 1u << slot;
        }
        assert(seen == (1u << n) - 1);
        ++cases;
      } while (std::next_permutation(slots.begin(), slots.begin() + n));
    }
  }
  printf("PASS %u slot layouts with valid wrestler indices and preserved humans\n", cases);
  // The running stage with every human/CPU layout. Only the last connected
  // human may be released, and nothing but the departed counter may change.
  unsigned released = 0, held = 0;
  for (unsigned n = 2; n <= 4; ++n) {
    for (unsigned mask = 1; mask < (1u << n) - 1; ++mask) {
      for (unsigned gone = 0; gone < (1u << n); ++gone) {
        if (gone & mask) continue; // Only humans can leave.
        for (unsigned local = 0; local < n; ++local) {
          if ((mask | gone) & (1u << local)) continue;
          for (unsigned stage : {5u, 6u, 7u}) {
            Memory m = initial;
            C side;
            side.view.capacity = n;
            side.gameThread = std::this_thread::get_id();
            side.started = true;
            C::write(m.seats.data() + 8, n);
            C::write(m.seats.data() + 12, n);
            C::write(m.seats.data() + 28, 16);
            C::write(m.TranslateVirtual(0x82c6a334), 0xabf7d200);
            auto *r = m.sync.data();
            unsigned left = 0;
            for (unsigned i = 0; i < n; ++i) {
              bool cpu = (mask & (1u << i)) != 0;
              auto *s = C::seat(m.seats.data(), i);
              C::write(r + 60 * i, i);
              C::write(r + 60 * i + 4, i);
              C::write(r + 60 * i + 8, cpu ? ~0u : 0);
              if (gone & (1u << i)) C::write(r + 60 * i + 32, ++left);
              if (!cpu) continue;
              side.applied[i] = C::roster[i];
              C::write(s + 8, 0x43505500u + i);
              C::write(s + 12, i);
              C::write(s + 304, side.applied[i]);
              std::memcpy(s + 16, "CPU ", 4);
            }
            C::write(r + 1392, local);
            C::write(r + 1396, n);
            C::write(r + 1968, left);
            C::write(r + 1972, stage);
            auto want = m.sync;
            unsigned humans = 0;
            for (unsigned i = 0; i < n; ++i) humans += !((mask | gone) & (1u << i));
            bool release = stage == 6 && humans == 1;
            if (release) C::write(want.data() + 1968, n - 1);
            side.tick(m);
            assert(m.sync == want);
            side.tick(m); // Must stay put on later frames.
            assert(m.sync == want);
            ++(release ? released : held);
          }
        }
      }
    }
  }
  assert(released && held);
  printf("PASS %u last-human matches released, %u others left waiting\n", released, held);
  puts("PASS mixed P1/P3 load and entrance checks on both consoles and pending human guard");
  puts("PASS P2 CPU load acknowledgement and human slot guards");
  puts("PASS 100 add/reroll/remove cycles, P1 protection, guest sync, CPU "
       "flags, cleanup");
}
