#define NOMINMAX
#include "rex/net/rexnet_ffi.h"
#include "rex/net/svr_standings.h"
#include <cassert>
#include <windows.h>
using namespace rex::standings;
struct Wire {
  RexNetHandle *h;
  struct Link {
    RexNetPeerId peer;
    unsigned virtual_ip;
    bool control_linked, is_relay;
  };
  std::vector<Link> links;
  auto SnapshotConnections() { return links; }
  static Id XuidFromPeer(RexNetPeerId p) {
    Id x = 0;
    memcpy(&x, p.bytes + 2, 7);
    return x | 0xe000000000000000ULL;
  }
  void SendDatagram(unsigned ip, uint16_t src, uint16_t dst, const char *data,
                    unsigned size) {
    rexnet_send_datagram(h, ip, src, dst, (const uint8_t *)data, size, false);
  }
};
int main(int argc, char **argv) {
  bool host = argc == 1;
  RexNetConfig cfg{};
  cfg.data_dir = host ? "host-id" : "guest-id";
  cfg.title_id = 0x54510826;
  cfg.display_name = host ? "Host" : "Guest";
  cfg.force_tunnel = true;
  cfg.listen_port = host ? 30740 : 30741;
  rexnet_set_log_sink([](uint32_t, const char *m) {
    puts(m);
    fflush(stdout);
  });
  Wire wire{rexnet_init(&cfg)};
  assert(wire.h);
  RexNetPeerId me{};
  rexnet_local_peer_id(wire.h, &me);
  Id self = wire.XuidFromPeer(me);
  auto file = std::filesystem::temp_directory_path() /
              ("svr09-test-" + std::to_string(GetCurrentProcessId()) + ".txt");
  server.init(host ? 1 : 2, self, cfg.display_name, file);
  {
    Page empty;
    uint8_t spec[136]{}, id[8]{};
    put(spec,4);
    put(id,self,8);
    assert(empty.setup(spec,1,1));
    std::vector<uint8_t> data(empty.bytes);
    assert(empty.fill(4096,data.data())==0 && get(data.data())==1 && get(data.data()+16)==0);
    assert(empty.fill(4096,data.data(),id)==1);
    assert(get(data.data()+12)==0 && get(data.data()+32)==0);
    assert(std::string((char*)data.data()+48)==cfg.display_name);
    put(id,self+1,8);
    assert(empty.fill(4096,data.data(),id)==0 && server.board(4).empty());
    puts("PASS empty public board, local name, unranked personal record and other ID");
  }

  uint8_t props[96]{};
  put(props, 0x2000008b);
  put(props + 16, host ? 50 : 75, 8);
  put(props + 24, 0x10000090);
  put(props + 40, 1);
  put(props + 48, host ? 0x10000092 : 0x10000091);
  put(props + 64, 1);
  put(props + 72, 0x1000008f);
  put(props + 88, 3);
  auto r = report(self, 4, props, 4);
  assert(r.fields[3] == 1 && r.fields[2] == 3);
  server.open(34, 8);
  server.submit(r);
  assert(server.board(4).empty() && server.pending.empty());
  server.open(34, 0x18);
  server.start();
  for (unsigned v : {4, 6, 7, 8, 9, 10}) {
    r.view = v;
    server.submit(r);
    server.submit(r);
  }
  auto start = GetTickCount64();
  bool done = false;
  while (GetTickCount64() - start < 20000) {

    RexNetEvent e{};
    while (rexnet_poll_event(wire.h, &e)) {
      if (e.kind == REXNET_EVENT_PEER_CONNECTED)
        rexnet_punch_peer(wire.h, &e.peer);
      if (e.kind == REXNET_EVENT_PEER_CONNECTED)
        wire.links.push_back({e.peer, e.virtual_ip, true, false});
      if (e.kind == REXNET_EVENT_DATAGRAM && e.port == port &&
          e.src_port == port && !wire.links.empty())
        server.receive(wire.XuidFromPeer(wire.links.front().peer),
                       std::string((char *)e.data, e.data_len));
    }
    server.tick(wire);
    done = true;
    for (unsigned v : {4, 6, 7, 8, 9, 10}) {
      auto rows = server.board(v);
      if (rows.size() != 2) {
        done = false;
        break;
      }
      assert(rows[0].name == "Guest" && rows[0].fields[4] == 1 &&
             rows[1].fields[5] == 1);
    }
    if (done && server.pending.empty())
      break;
    Sleep(50);
  }
  if (!done) {
    printf("timeout, %zu peers %zu rows\n", wire.links.size(),
           server.board(4).size());
    return 1;
  }
  uint8_t spec[136]{};
  put(spec, 4);
  put(spec + 4, 1);
  put(spec + 8, 6, 2);
  Page page;
  assert(page.setup(spec, 1, 2));
  std::vector<uint8_t> buf(page.bytes);
  assert(page.fill(4096, buf.data()) == 2 && get(buf.data() + 32) == 1 &&
         get(buf.data() + 40, 8) == 75 && get(buf.data() + 136) == 1);
  uint8_t filter[8];
  put(filter, self, 8);
  assert(page.fill(4096, buf.data(), filter) == 1 &&
         get(buf.data() + 24, 8) == self);
  if (host) {
    Sleep(2500);
    server.tick(wire);
    Sleep(800);
    assert(!server.dirty);
    server.init(1, self, "Host", file);
    assert(server.board(4).size() == 2);
    server.open(34, 0x18);
    server.start();
    r.view = 4;
    server.submit(r);
    assert(server.board(4)[1].fields[3] == 1);
    server.start();
    server.submit(r);
    assert(server.board(4)[1].fields[3] == 2);
    assert(week(4 * 86400) != week(4 * 86400 - 1));
    std::filesystem::remove(file);
  }
  puts("PASS all boards, duplicate suppression, ranked filter, order and Xbox "
       "readback");
  return 0;
}

