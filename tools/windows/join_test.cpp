#define NOMINMAX
#include "rex/net/svr_match.h"
#include "rex/net/rexnet_ffi.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
int main(int argc,char** argv){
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
    bool found=false;
    auto start=GetTickCount64();
    for(int i=0;GetTickCount64()-start<30000;i++){
        if(!host && !found && i%20==0)rexnet_session_search(h);
        RexNetEvent ev{};
        while(rexnet_poll_event(h,&ev)){
            printf("event %u ip %x\n",ev.kind,ev.virtual_ip);fflush(stdout);
            if(ev.kind==REXNET_EVENT_PEER_CONNECTED)remote=ev.virtual_ip;
            if(ev.kind==REXNET_EVENT_SESSION_FOUND){
                if(ev.data_len!=368+qos.size() || memcmp(id,ev.data,16) || ev.port!=4 || ev.src_port!=3) return 7;
                std::vector<uint8_t> details(ev.data+16,ev.data+ev.data_len);
                probes.split(ev.data,details);
                if(probes.lookup(id)!=qos || !probes.lookup(stale).empty()) return 10;
                puts("QoS data verified, stale session ignored");
                auto info=MatchInfo::decode(details);
                if(info.encode()!=blob || info.bytes()!=656) return 8;
                uint8_t entry[92]{}, payload[656]{};
                info.write(entry,payload,0x1000);
                auto get=MatchInfo::get;
                if(get(entry+76)!=26 || get(entry+80)!=4 || get(entry+84)!=0x1000 ||
                   get(entry+88)!=0x1270 || payload[8]!=1 || payload[608]!=2 ||
                   get(payload+620)!=12345 || get(payload+652)!=0x800c) return 9;
                puts("26 properties, 4 contexts, 3/4 open verified");
                found=true;
            }
            if(ev.kind==REXNET_EVENT_DATAGRAM && ev.data_len==4 && ev.port==3074){
                if(host && !memcmp(ev.data,"PING",4)){
                    rexnet_send_datagram(h,ev.virtual_ip,3074,3074,(const uint8_t*)"PONG",4,false);
                    Sleep(500);puts("host replied");return 0;
                }
                if(!host && found && !memcmp(ev.data,"PONG",4)){puts("session + round trip passed");return 0;}
            }
        }
        if(!host && found && remote && i%5==0)rexnet_send_datagram(h,remote,3074,3074,(const uint8_t*)"PING",4,false);
        Sleep(100);
    }
    return 3;
}


