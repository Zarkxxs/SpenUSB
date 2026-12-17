#pragma once
#include "hardware.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <regex>
#include <stdexcept>
#include <string>
#include <utility>

struct Event {
    int64_t sec, us;
    uint16_t type, code;
    int32_t value;
};
static_assert(sizeof(Event)==24 && offsetof(Event,value)==20);
struct Pen {
    int x=-1,y=-1,pressure=0,tx=0,ty=0,distance=0;
    bool tool=false,rubber=false,down=false,button=false;
    bool present() const {return (tool||rubber)&&x>=0&&y>=0;}
};
struct Decoder {
    Hardware caps;
    Pen pen;
    Event event{};
    size_t used=0;
    template<class F> void feed(const char* p,size_t n,F report){
        if(caps.bytes==16)decode<16>(p,n,report);
        else decode<24>(p,n,report);
    }
    template<size_t Bytes,class F> void decode(const char* p,size_t n,F& report){
        while(n){
            // The common case is a whole record. Keep the partial-read path separate.
            if(used==0&&n>=Bytes){
                std::memcpy(&event,p,Bytes);
                p+=Bytes;n-=Bytes;
            }else{
                size_t len=std::min(n,Bytes-used);
                std::memcpy(reinterpret_cast<char*>(&event)+used,p,len);
                p+=len; n-=len; used+=len;
                if(used!=Bytes) continue;
            }
            if constexpr(Bytes==16){
                struct ShortEvent{int32_t sec,us;uint16_t type,code;int32_t value;} e;
                static_assert(sizeof e==16);
                std::memcpy(&e,&event,16);
                event={e.sec,e.us,e.type,e.code,e.value};
            }
            used=0;
            auto [s,u,t,c,v]=event;
            if(s<0||s>10000000000LL||u<0||u>=1000000||t>31)
                throw std::runtime_error("Invalid evdev framing");
            if(t==0 && c==3) throw std::runtime_error("SYN_DROPPED: lift pen and reconnect");
            if(t==0 && c==0){
                report(pen,s*1000000+u);
                if(!pen.tool&&!pen.rubber) pen={};
            }
            if(t==1 && (v==0||v==1)){
                if(c==320) pen.tool=v;
                if(c==321) pen.rubber=v;
                if(c==330) pen.down=v;
                if(c==331) pen.button=v;
            }
            if(t!=3) continue;
            switch(c){
            case 0:pen.x=caps.x.read(v)-caps.x.lo;break;
            case 1:pen.y=caps.y.read(v)-caps.y.lo;break;
            case 24:pen.pressure=caps.force.read(v)-caps.force.lo;break;
            case 25:pen.distance=caps.distance.read(v);break;
            case 26:pen.tx=std::clamp(caps.tx.read(v),-90,90);break;
            case 27:pen.ty=std::clamp(caps.ty.read(v),-90,90);break;
            }
        }
    }
};
struct Area {
    double x=0,y=0,w=1,h=1;
    int rotation=270;
    static double reciprocal(int span){
        double scale=1./span;
        return scale*span<1?std::nextafter(scale,1.):scale;
    }
    double invX=reciprocal(14679),invY=reciprocal(23487);
    void bind(const Hardware& caps){invX=reciprocal(caps.x.span());invY=reciprocal(caps.y.span());}
    std::pair<double,double> map(double a,double b)const{
        a=std::clamp((a*invX-x)/w,0.,1.);
        b=std::clamp((b*invY-y)/h,0.,1.);
        switch(rotation){
        case 90:return {1-b,a};
        case 180:return {1-a,1-b};
        case 270:return {b,1-a};
        default:return {a,b};
        }
    }
    void lock(double ratio,double physicalRatio=23487./14679){
        if(rotation%180) ratio=1/ratio;
        double r=ratio*physicalRatio;
        double nw=std::min(w,h*r),nh=nw/r;
        x+=(w-nw)/2;y+=(h-nh)/2;w=nw;h=nh;
    }
};
inline unsigned pressure(int v,double gamma,double inv=1./4095){
    return unsigned(std::lround(1024*std::pow(v*inv,gamma)));
}
