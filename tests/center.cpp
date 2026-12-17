#include "../src/outline.hpp"
#include "../src/transport.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <shlobj.h>
#include <chrono>

// Manual, no-injection check with the saved Windows mapping and a physical tablet.
int main()try{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto t=identify(query("get-serialno","-d"),query("devices -l",""));
    Hardware h;
    Stage stage{};
    detect(h,stage,[&](std::string s){return query("shell "+s,t.selector);});
    wchar_t base[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,base)))return 2;
    std::ifstream f(std::filesystem::path(base)/L"SpenUSB"/t.key/"profiles.cfg");
    Settings settings;
    if(!settings.decode(std::string(std::istreambuf_iterator<char>(f),{})))return 3;
    auto q=settings.profiles[settings.mode];
    q.sx=h.mmX;q.sy=h.mmY;
    std::vector<RECT> screens;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR,HDC,LPRECT r,LPARAM p)->BOOL{
        reinterpret_cast<std::vector<RECT>*>(p)->push_back(*r);return TRUE;
    },LPARAM(&screens));
    auto rect=screens.at(q.monitor);
    int width=rect.right-rect.left,height=rect.bottom-rect.top;
    if(q.lock)q.resize(q.w,q.h,double(width)/height);
    Area a=q.raw();a.bind(h);
    Outline screen;
    screen.set(t.selector.substr(3),q,settings.mode);
    Stream input("exec-out /system/bin/cat "+h.node,t.selector);
    Decoder decoder{h};
    std::atomic<int> taps=0;
    std::thread reader([&]{
        bool down=false;
        char buf[8192];
        try{
            while(auto n=input.read(buf,sizeof buf)){
                decoder.feed(buf,n,[&](Pen p,int64_t){
                    if(!down&&p.down&&p.present()){
                        auto [u,v]=a.map(p.x,p.y);
                        std::cout<<"Contact delta from display center (px) "
                            <<std::lround(u*(width-1))-width/2<<" "<<std::lround(v*(height-1))-height/2<<std::endl;
                        ++taps;
                    }
                    down=p.down&&p.present();
                });
            }
        }catch(...){std::cerr<<"Invalid stream\n";}
    });
    for(int i=0;i<120&&taps<6&&screen.state>=0;i++){
        if(i==4)std::cout<<"Outline state "<<screen.state<<" monitor "<<width<<" x "<<height<<std::endl;
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    input.stop();reader.join();
    screen.stop();
    std::cout<<"Contacts "<<taps<<std::endl;
    return taps?0:1;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 2;}
