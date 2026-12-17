#include "../src/outline.hpp"
#include <chrono>
#define VERIFY(e) if(!(e))return __LINE__
struct OutlineTest {
    static int run(){
        using namespace std::chrono_literals;
        Outline::Server server;
        Profile q;
        server.data=outlineData(q,false);
        VERIFY(server.open());
        auto request=[&](const std::string& path){
            auto s=Outline::local();
            if(connect(s,(sockaddr*)&server.addr,sizeof server.addr)!=0)return Outline::invalid;
            Outline::writeAll(s,"GET "+path+" HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            return s;
        };
        auto readUntil=[](auto s,const std::string& until){
            char b[4096];
            std::string data;
            while(data.find(until)==std::string::npos){
                auto n=recv(s,b,sizeof b,0);
                if(n<=0)return false;
                data.append(b,n);
            }
            return true;
        };
        auto bad=request("/wrong");
        VERIFY(readUntil(bad,"404 Not Found"));Outline::drop(bad);
        auto page=request(server.route);
        VERIFY(readUntil(page,"</script>"));Outline::drop(page);
        auto events=request(server.route+"updates");
        VERIFY(readUntil(events,"data: "+outlineData(q,false)+"\n\n"));
        q.w=.5;q.h=.4;q.place(.5,.5);
        server.publish(outlineData(q,true));
        VERIFY(readUntil(events,"data: "+outlineData(q,true)+"\n\n"));
        auto idle=Outline::local();
        VERIFY(connect(idle,(sockaddr*)&server.addr,sizeof server.addr)==0);
        std::this_thread::sleep_for(20ms);
        server.finish();
        Outline::drop(idle);
        VERIFY(readUntil(events,"event: end"));
        Outline::drop(events);
        return 0;
    }
};
int main(){
#ifdef _WIN32
    WSADATA info{};
    VERIFY(WSAStartup(MAKEWORD(2,2),&info)==0);
#endif
    for(int i=0;i<5;i++){
        int r=OutlineTest::run();
        if(r)return r;
    }
#ifdef _WIN32
    WSACleanup();
#endif
}
