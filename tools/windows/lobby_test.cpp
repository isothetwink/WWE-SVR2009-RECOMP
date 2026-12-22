#include <rex/net/svr_lobby.h>
#include <cassert>
#include <cstdio>
using namespace rex::lan;
int main(){
  uint8_t session[8]={0xae,1,3,4,5,6,7,8}, result[8]{}, p1[4]{}, remote[8]={0xe0,1};
  for(int i=0;i<100;i++) {
    lobby.reset(session,2,true);
    assert(lobby.lookup(result) && result[0]==0xae && result[7]==8);
    for(int j=0;j<2;j++) {
      auto s=lobby.update(true,true,p1,1);
      assert(s.open==1 && s.total==2 && s.publish);
    }
    assert(lobby.update(true,false,remote,1).open==0);
    assert(lobby.update(false,false,remote,1).open==1);
    assert(lobby.update(false,true,p1,1).open==2);
    assert(lobby.update(false,true,p1,1).open==2);
    lobby.reset();
    assert(!lobby.lookup(result));
    assert(!lobby.update(false,true,p1,1).publish);
    lobby.reset(session,2,false);
    assert(!lobby.update(true,true,p1,1).publish);
  }
  for(auto ip : {0x0a4dffafu,0x0a4dfffeu,0x7f000001u}) assert(LocalDestination(ip,0x0a4dffaf,0x0a4dfffe));
  assert(!LocalDestination(0x0a4dff36,0x0a4dffaf,0x0a4dfffe));
  puts("PASS 100 host cycles, duplicate P1 join/leave, remote join/leave, ID cleanup, guest isolation, local and peer routes");
}
