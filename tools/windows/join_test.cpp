#define NOMINMAX
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include "rex/net/svr_lobby.h"
#include "rex/net/svr_cpu.h"
#include "rex/net/svr_match.h"
#include "rex/net/rexnet_ffi.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
struct CpuNet {
    RexNetHandle* handle;
    unsigned remote;
    struct Link { bool control_linked; unsigned virtual_ip; };
    std::array<Link,1> SnapshotConnections(){ return {Link{true,remote}}; }
    void SendDatagram(unsigned dest,unsigned src,unsigned port,const uint8_t* bytes,unsigned n){
        rexnet_send_datagram(handle,dest,src,port,bytes,n,false);
    }
};
int main(int argc,char** argv){
    auto parse=[](uint32_t ip) {
        char text[15]{};
        if(!rex::lan::FormatGuestAddress(ip,text,sizeof(text))) return uint32_t(0);
        return uint32_t(ntohl(inet_addr(text)));
    };
    char buf[16]{};
    if(!rex::lan::FormatGuestAddress(0x0a4dffafu,buf,15) || strcmp(buf,"10.77.255.175") ||
       !rex::lan::FormatGuestAddress(0x0a4dffa6u,buf,15) || strcmp(buf,"10.77.255.166") ||
       !rex::lan::FormatGuestAddress(0xffffffffu,buf,16) || strcmp(buf,"255.255.255.255") ||
       rex::lan::FormatGuestAddress(0xffffffffu,buf,15) || buf[0] ||
       rex::lan::FormatGuestAddress(0,nullptr,0)) return 15;
    for(unsigned i=0;i<65536;++i) {
        uint32_t ip=0x0a4d0000u|i;
        if(parse(ip)!=ip) return 16;
    }
    puts("Full virtual subnet passed address round trip");
    bool host=argc==1;
    RexNetConfig cfg{};
    cfg.data_dir=host?"host-id":"guest-id";
    cfg.title_id=0x54510826;
    cfg.display_name=host?"Host":"Guest";
    cfg.force_tunnel=true;
    cfg.listen_port=host?30740:30741;
    rexnet_set_log_sink([](uint32_t,const char* msg){printf("%s\n",msg);fflush(stdout);}); auto h=rexnet_init(&cfg);
    if(!h)return 2;
    unsigned char id[16]={9,8,7,6};
    using namespace rex::lan;
    for(uint32_t i=0x64;i<=0x8a;i++){
        uint32_t key=(i==0x64?0x20000000:0x10000000)|i;
        uint8_t val[8]{};
        MatchInfo::put(val,i);
        MatchInfo::put(val+4,12345);
        settings.property(key,val,MatchInfo::width(key));
    }
    for(uint32_t c:{0,1,0x800a,0x800b}) settings.context(c,c+1);
    auto blob=settings.snapshot();
    if(blob.size()!=352) return 4;
    for(unsigned offset:{0,8,20,320}){
        auto bad=blob;
        MatchInfo::put(bad.data()+offset,offset==20?MatchInfo::get(blob.data()+8):0xffffffff);
        if(MatchInfo::decode(bad).bytes()) return 5;
    }
    auto truncated=blob;
    truncated.pop_back();
    if(MatchInfo::decode(truncated).bytes()) return 6;
    settings.setName("Bad/name");
    if(settings.snapshot()!=blob) return 11;
    settings.setName("Host Name-12345");
    blob=settings.snapshot();
    auto badTag=blob;
    badTag.back()=0;
    if(MatchInfo::decode(badTag).bytes()) return 12;
    if(host)rexnet_svr_session_create(h,id,4,3,true,blob.data(),uint32_t(blob.size()));
    const std::vector<uint8_t> qos{0,4,'H','o','s','t',0,2,0,1};
    uint8_t stale[8]{42};
    if(host){
        auto updated=blob;
        updated.insert(updated.end(),qos.begin(),qos.end());
        rexnet_svr_session_details(h,id,updated.data(),uint32_t(updated.size()));
        rexnet_svr_session_details(h,stale,blob.data(),uint32_t(blob.size()));
    }
    unsigned remote=0;
    bool found=false, receivedCpu=false;
    CpuSeats seats;
    seats.reset(id,4,host);
    if(host) { seats.target={0,0,139,103}; seats.revision=1; }
    auto start=GetTickCount64();
    for(int i=0;GetTickCount64()-start<30000;i++){
        if(!host && !found && i%20==0)rexnet_session_search(h);
        RexNetEvent ev{};
        while(rexnet_poll_event(h,&ev)){
            printf("event %u ip %x\n",ev.kind,ev.virtual_ip);fflush(stdout);
            if(ev.kind==REXNET_EVENT_PEER_CONNECTED)remote=parse(ev.virtual_ip);
            if(ev.kind==REXNET_EVENT_SESSION_FOUND){
                if(ev.data_len!=16+blob.size()+qos.size() || memcmp(id,ev.data,16) || ev.port!=4 || ev.src_port!=3) return 7;
                std::vector<uint8_t> details(ev.data+16,ev.data+ev.data_len);
                probes.split(ev.data,details);
                if(probes.lookup(id)!=qos || !probes.lookup(stale).empty()) return 10;
                puts("QoS data verified, stale session ignored");
                auto info=MatchInfo::decode(details);
                if(info.encode()!=blob || info.bytes()!=712) return 8;
                uint8_t entry[92]{}, payload[712]{};
                info.write(entry,payload,0x1000);
                auto get=MatchInfo::get;
                if(get(entry+76)!=27 || get(entry+80)!=4 || get(entry+84)!=0x1000 ||
                   get(entry+88)!=0x1288 || payload[8]!=1 || payload[608]!=2 ||
                   get(payload+620)!=12345 || get(payload+676)!=0x800c) return 9;
                if(get(payload+624)!=0x40008109 || payload[632]!=4 ||
                   get(payload+640)!=16 || get(payload+644)!=0x12a8) return 13;
                const char expected[]="Host Name-12345";
                for(unsigned j=0;j<16;++j)
                    if(payload[680+2*j] || payload[681+2*j]!=expected[j]) return 14;
                puts("27 properties including host name, 4 contexts, 3/4 open verified");
                found=true;
            }
            if(!host && ev.kind==REXNET_EVENT_DATAGRAM && ev.port==CpuSeats::port){
                if(!receivedCpu) {
                    seats.hostVip=remote;
                    seats.receive(ev.virtual_ip,ev.data,ev.data_len);
                    if(seats.target[2]!=139 || seats.target[3]!=103) return 17;
                    puts("Host CPU picks received over game tunnel");
                    receivedCpu=true;
                }
            }
            if(ev.kind==REXNET_EVENT_DATAGRAM && ev.data_len==4 && ev.port==(host?1000:1001)){
                if(host && !memcmp(ev.data,"PING",4)){
                    rexnet_send_datagram(h,parse(ev.virtual_ip),1000,1001,(const uint8_t*)"PONG",4,false);
                    Sleep(500);puts("host replied");return 0;
                }
                if(!host && found && !memcmp(ev.data,"PONG",4)){puts("session + round trip passed");return 0;}
            }
        }
        if(host && remote) { CpuNet net{h,remote}; seats.broadcast(net); }
        if(!host && found && receivedCpu && remote && i%5==0)rexnet_send_datagram(h,remote,1001,1000,(const uint8_t*)"PING",4,false);
        Sleep(100);
    }
    return 3;
}


