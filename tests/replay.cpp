#include "core.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
#include <fstream>
#include <iostream>
// Local-only CPU comparison. Uses prior exec-out report coordinates, never exports them.
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream f(argv[1]);
    std::string line;
    std::vector<Event> packets;
    int64_t count=0;
    while(std::getline(f,line)){
        long long k;
        int x,y;
        if(std::sscanf(line.c_str(),"exec,%lld,%*f,%d,%d",&k,&x,&y)!=3)continue;
        if(count++==0)packets.push_back({k/1000000,k%1000000,1,320,1});
        packets.push_back({k/1000000,k%1000000,3,0,x});
        packets.push_back({k/1000000,k%1000000,3,1,y});
        packets.push_back({k/1000000,k%1000000,0,0,0});
    }
    if(count<100)return 1;
    Decoder d;
    Area a;
    double sum=0;
    for(int trial=0;trial<7;trial++){
        auto start=std::chrono::steady_clock::now();
        for(int loop=0;loop<400;loop++)
            d.feed((char*)packets.data(),packets.size()*sizeof(Event),[&](Pen p,int64_t){
                auto [u,v]=a.map(p.x,p.y);sum+=u+v;
            });
        auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        std::cout<<ns/(400.*count)<<" ";
    }
    return !std::isfinite(sum)||sum==0;
}
