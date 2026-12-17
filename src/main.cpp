#include "output.hpp"
#include <cstdio>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>
#include <fstream>
#include <atomic>

std::atomic<DWORD> ui;
BOOL WINAPI interrupt(DWORD){
    return PostThreadMessage(ui,WM_QUIT,0,0);
}
#include "transport.hpp"
long long ticks(){LARGE_INTEGER x;QueryPerformanceCounter(&x);return x.QuadPart;}
struct Sample{long long kernel,arrival,start,end;int mode;};
int main(int argc,char** argv) try{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Output out;
    out.target={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    bool inject=false,lock=false,probe=false,record=false;
    const bool testKeys=argc==2 && std::string(argv[1])=="--test-hotkeys";
    int duration=0;
    for(int i=1;i<argc;i++){
        std::string arg=argv[i];
        auto number=[&](double lo,double hi){
            if(++i>=argc) throw std::runtime_error("Missing number");
            size_t count;
            double v=std::stod(argv[i],&count);
            if(!(v>=lo&&v<=hi)||count!=std::strlen(argv[i])) throw std::runtime_error("Invalid value");
            return v;
        };
        if(testKeys) break;
        if(arg=="--game"||arg=="--ink"){inject=true;out.ink=arg=="--ink";}
        else if(arg=="--probe") probe=true;
        else if(arg=="--click") out.click=true;
        else if(arg=="--lock") lock=true;
        else if(arg=="--csv") record=true;
        else if(arg=="--seconds") duration=int(number(1,3600));
        else if(arg=="--gamma") out.gamma=number(.1,5);
        else if(arg=="--rotate"){
            auto v=number(0,270);
            if(std::fmod(v,90)) throw std::runtime_error("Use quarter turns");
            out.game.rotation=out.writing.rotation=int(v);
        }else if(arg=="--area"){
            auto& a=out.game;
            a.x=number(0,1);a.y=number(0,1);a.w=number(.001,1-a.x);a.h=number(.001,1-a.y);
        }else if(arg=="--monitor"){
            std::vector<RECT> screens;
            EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR,HDC,LPRECT r,LPARAM data)->BOOL{
                reinterpret_cast<std::vector<RECT>*>(data)->push_back(*r);return TRUE;
            },LPARAM(&screens));
            out.target=screens.at(size_t(number(0,double(screens.size())-1)));
        }else{
            std::cout<<"spen [--test-hotkeys | --probe | --game | --ink] [--click] [--area x y w h] [--lock] [--rotate degrees] [--monitor index] [--gamma n] [--seconds n] [--csv]\n";
            return arg=="--help"?0:1;
        }
    }
    Hardware caps;
    Target target;
    if(!testKeys){
        Stage stage=Stage::usb;
        try{
            target=identify(query("get-serialno","-d"),query("devices -l",""));
            detect(caps,stage,[&](std::string args){return query("shell "+args,target.selector);});
        }catch(...){
            if(probe)std::cout<<report(caps,stage,false);
            throw;
        }
        if(probe){std::cout<<report(caps,stage,false);return 0;}
        if(lock) out.game.lock(double(out.target.right-out.target.left)/(out.target.bottom-out.target.top),caps.mmY/caps.mmX);
        out.bind(caps);
        std::cout<<caps.model<<" "<<caps.node<<std::endl;
    }
    ui=GetCurrentThreadId();
    MSG msg{};
    PeekMessage(&msg,nullptr,0,0,PM_NOREMOVE);
    constexpr UINT mods=MOD_CONTROL|MOD_ALT|MOD_NOREPEAT;
    bool stopKey=RegisterHotKey(nullptr,1,mods,VK_F12);
    if(!stopKey&&(inject||testKeys))
        throw std::runtime_error("Ctrl+Alt+F12 unavailable. Close other SpenUSB instances.");
    std::cout<<(stopKey?"Stop: Ctrl+Alt+F12 or Ctrl+C\n":"Stop: Ctrl+C\n");
    if(inject||testKeys){
        bool f11=RegisterHotKey(nullptr,2,mods,VK_F11);
        bool m=RegisterHotKey(nullptr,3,mods,'M');
        if(!f11&&!m) throw std::runtime_error("Both mode shortcuts are in use");
        std::cout<<"Switch: Ctrl+Alt+F11 "<<(f11?"enabled":"unavailable")
                 <<" | Ctrl+Alt+M "<<(m?"enabled":"unavailable")<<std::endl;
    }
    auto showMode=[&]{
        std::cout<<(testKeys?"Hotkey test | ":"")<<"Mode: "<<(out.ink?"Writing":"Gaming")
                 <<" | Rotation: "<<out.game.rotation<<std::endl;
    };
    auto switchMode=[&]{
        out.release();
        out.ink=!out.ink;
    };
    auto isSwitch=[&]{return msg.message==WM_HOTKEY&&(msg.wParam==2||msg.wParam==3);};
    SetConsoleCtrlHandler(interrupt,TRUE);
    if(testKeys) duration=45;
    if(duration&&!SetTimer(nullptr,1,duration*1000,nullptr)) throw std::runtime_error("Timer failed");
    if(testKeys){
        showMode();
        while(GetMessage(&msg,nullptr,0,0)>0){
            if(msg.message==WM_TIMER||(msg.message==WM_HOTKEY&&msg.wParam==1)) break;
            if(isSwitch()){switchMode();showMode();}
        }
        return 0;
    }
    std::vector<Sample> samples;
    if(record) samples.reserve(250000);
    Stream stream("exec-out /system/bin/cat "+caps.node,target.selector);
    std::mutex gate;
    bool stopped=false,failed=false;
    long long first=0,last=0,count=0,valid=0;
    if(inject) showMode();
    else std::cout<<"Measurement only. Start with --game or --ink to enable mode switching."<<std::endl;
    std::thread worker([&]{
        try{
            Decoder decoder{caps};
            char bytes[8192];
            while(auto n=stream.read(bytes,sizeof bytes)){
                auto arrival=record?ticks():0;
                decoder.feed(bytes,n,[&](Pen p,long long k){
                    auto start=record?ticks():0;
                    std::lock_guard guard(gate);
                    if(stopped) return;
                    if(!count++) first=k;
                    last=k;
                    valid+=p.present();
                    if(inject) out.send(p);
                    if(record&&samples.size()<250000)
                        samples.push_back({k,arrival,start,ticks(),inject?1+int(out.ink):0});
                });
            }
            std::lock_guard guard(gate);
            if(!stopped) failed=true;
        }catch(const std::exception& e){
            failed=true;
            std::cerr<<e.what()<<'\n';
        }
        PostThreadMessage(ui,WM_QUIT,0,0);
    });
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.message==WM_TIMER||(msg.message==WM_HOTKEY&&msg.wParam==1)) break;
        if(inject&&isSwitch()){
            try{
                std::lock_guard guard(gate);
                switchMode();
            }catch(const std::exception& e){
                std::cerr<<"Switch failed: "<<e.what()<<std::endl;
                break;
            }
            showMode();
        }
    }
    {
        std::lock_guard guard(gate);
        stopped=true;
        try{out.release();}catch(...){std::cerr<<"Release failed\n";}
    }
    stream.stop();worker.join();
    if(record){
        LARGE_INTEGER freq; QueryPerformanceFrequency(&freq);
        std::ofstream file("spen.csv");
        file<<"kernel_us,arrival_qpc,qpc_hz,callback_us,mode\n";
        for(auto s:samples) file<<s.kernel<<','<<s.arrival<<','<<freq.QuadPart<<','<<(s.end-s.start)*1e6/freq.QuadPart<<','<<s.mode<<'\n';
        if(!file) throw std::runtime_error("CSV write failed");
    }
    std::cout<<count<<" reports, "<<valid<<" in range, "<<(last>first?(count-1)*1e6/(last-first):0)<<" Hz including gaps\n";
    if(failed) std::cerr<<"Stream ended unexpectedly. Check USB, lift pen and restart.\n";
    return failed?1:0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
