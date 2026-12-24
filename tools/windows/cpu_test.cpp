// Build with cl /EHsc /std:c++20 /I<SDK>/include cpu_test.cpp
#include <cassert>
#include <fstream>
#include <rex/net/svr_cpu.h>
using rex::lan::CpuSeats;
using C = CpuSeats;
struct Memory {
  std::vector<uint8_t> globals = std::vector<uint8_t>(0x560000);
  std::array<uint8_t, 16000> seats{};
  std::array<uint8_t, 1024> match{};
  std::array<uint8_t, 2048> sync{};
  uint8_t *TranslateVirtual(uint32_t a) {
    if (a == 0xabf7d200) return sync.data();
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
int main(int argc, char **argv) {
  Memory initial;
  initial.load(argc, argv);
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
  puts("PASS mixed P1/P3 load and entrance checks on both consoles and pending human guard");
  puts("PASS P2 CPU load acknowledgement and human slot guards");
  puts("PASS 100 add/reroll/remove cycles, P1 protection, guest sync, CPU "
       "flags, cleanup");
}
