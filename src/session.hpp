#pragma once
#include "output.hpp"
#include "profile.hpp"
#include "transport.hpp"
#include <atomic>
#include <thread>
#include <mutex>
#include <vector>
#include <fstream>
#include <filesystem>

struct Session {
    std::thread worker;
    std::mutex gate;
    Stream* active=nullptr;
    bool cancelled=false;
    Output out;
    std::atomic<unsigned> reports{0};
    std::atomic<bool> connected{false};
    std::string result;
    Hardware hardware;
    Target target;
    Stage stage=Stage::usb;
    static constexpr UINT identified=WM_APP+3;
    static constexpr UINT done=WM_APP+1, ready=WM_APP+2;
    bool running() const{return worker.joinable();}
    void apply(const Settings& cfg,RECT target,const Hardware& h){
        std::lock_guard guard(gate);
        out.release();
        out.ink=cfg.mode;
        out.target=target;
        out.game=cfg.profiles[0].raw();
        out.writing=cfg.profiles[1].raw();
        out.click=cfg.profiles[0].click;
        out.gamma=cfg.profiles[1].gamma;
        out.bind(h);
    }
    void stop(){
        std::lock_guard guard(gate);
        cancelled=true;
        if(active)active->stop();
        out.release();
    }
    template<typename F> void stream(std::string command,std::string selector,F consume){
        Stream pipe(command,selector);
        {
            std::lock_guard guard(gate);
            if(cancelled)return;
            active=&pipe;
        }
        struct Cleanup{
            Session& s;
            ~Cleanup(){std::lock_guard guard(s.gate);s.active=nullptr;}
        } cleanup{*this};
        consume(pipe);
    }
    std::string inspect(std::string command,std::string selector){
        std::string data;
        stream(command,selector,[&](Stream& pipe){
            char buf[4096];
            while(auto n=pipe.read(buf,sizeof buf)){
                data.append(buf,n);
                if(data.size()>262144)throw std::runtime_error("Unexpected ADB response");
            }
        });
        return data;
    }
    struct Row{long long kernel,arrival,start,end;int mode;};
    static long long now(){LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart;}
    void start(HWND window,bool probe,bool measure,std::filesystem::path base,bool logging){
        cancelled=false;reports=0;result.clear();hardware={};target={};stage=Stage::usb;
        worker=std::thread([=,this]{
            std::vector<Row> rows;
            std::filesystem::path csv;
            try{
                target=identify(inspect("get-serialno","-d"),inspect("devices -l",""));
                detect(hardware,stage,[&](std::string cmd){return inspect("shell "+cmd,target.selector);});
                stage=Stage::profile;
                if(!SendMessage(window,identified,0,0))throw std::runtime_error("Profile activation cancelled");
                stage=Stage::detected;
                if(probe)result="Found "+hardware.model+" / "+hardware.node;
                else{
                    if(logging)csv=base/target.key/"spen.csv";
                    if(!csv.empty())rows.reserve(250000);
                    stream("exec-out /system/bin/cat "+hardware.node,target.selector,[&](Stream& pipe){
                        Decoder decoder{hardware};
                        stage=Stage::stream;
                        char buf[8192];
                        connected=true;
                        PostMessage(window,ready,0,0);
                        while(auto n=pipe.read(buf,sizeof buf)){
                            auto arrival=csv.empty()?0:now();
                            decoder.feed(buf,n,[&](Pen p,long long k){
                                auto begin=csv.empty()?0:now();
                                std::lock_guard guard(gate);
                                if(cancelled)return;
                                if(!measure)out.send(p);
                                ++reports;
                                if(!csv.empty()&&rows.size()<250000)
                                    rows.push_back({k,arrival,begin,now(),measure?0:1+int(out.ink)});
                            });
                        }
                    });
                    stage=Stage::ended;
                    result="USB stream ended. Reconnect to resume.";
                }
            }catch(const std::exception& e){if(stage==Stage::stream)stage=Stage::failed;result=e.what();}
            connected=false;
            {
                std::lock_guard guard(gate);
                if(cancelled){result="Disconnected";if(stage==Stage::ended)stage=Stage::stream;}
                try{out.release();}catch(...){result="Output release failed";}
            }
            if(!rows.empty()){
                LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
                std::ofstream f(csv);
                f<<"kernel_us,arrival_qpc,qpc_hz,callback_us,mode\n";
                for(auto r:rows)f<<r.kernel<<','<<r.arrival<<','<<hz.QuadPart<<','<<(r.end-r.start)*1e6/hz.QuadPart<<','<<r.mode<<'\n';
                f.close();
                if(!f)result="Could not save CSV";
            }
            PostMessage(window,done,0,0);
        });
    }
};
