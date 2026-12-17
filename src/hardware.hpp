#pragma once
#include <algorithm>
#include <cmath>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <array>
#include <cctype>

struct Axis {
    int lo=0,hi=0,res=0;
    int span()const{return hi-lo;}
    int read(int v)const{
        if(v<lo||v>hi)throw std::runtime_error("Invalid axis");
        return v;
    }
};
enum class SizeSource { fallback,reference,axis,display };
struct Hardware {
    std::string model,node;
    Axis x{0,14679},y{0,23487},force{0,4095},distance{0,255},tx{-63,63},ty{-63,63};
    int bytes=24;
    bool button=false,eraser=false;
    double mmX=146.79,mmY=234.87;
    SizeSource size=SizeSource::fallback;
    bool reference()const{return model=="SM-X510"&&x.lo==0&&y.lo==0&&x.hi==14679&&y.hi==23487;}
    void dimensions(const std::string& display){
        if(reference()){size=SizeSource::reference;mmX=146.79;mmY=234.87;return;}
        auto plausible=[](double a,double b){return a>=60&&b>=60&&a<=500&&b<=500;};
        if(x.res&&y.res){
            double a=double(x.span())/x.res,b=double(y.span())/y.res;
            if(plausible(a,b)){mmX=a;mmY=b;size=SizeSource::axis;return;}
        }
        std::smatch px,dpi;
        if(std::regex_search(display,px,std::regex(R"(\b(\d{3,5}) x (\d{3,5}),)"))&&
           std::regex_search(display,dpi,std::regex(R"(([\d.]{2,10}) x ([\d.]{2,10}) dpi)"))){
            double a=25.4*std::stod(px[1])/std::stod(dpi[1]);
            double b=25.4*std::stod(px[2])/std::stod(dpi[2]);
            if((a>b)!=(x.span()>y.span()))std::swap(a,b);
            if(plausible(a,b)){mmX=a;mmY=b;size=SizeSource::display;return;}
        }
        size=SizeSource::fallback;
        mmX=x.span();mmY=y.span();
    }
};
inline Axis axis(const std::string& block,const std::string& name){
    std::smatch m;
    if(!std::regex_search(block,m,std::regex("\\b"+name+R"(\s*:[^\r\n]*?min\s+(-?\d+),\s*max\s+(-?\d+)([^\r\n]*))")))return {};
    Axis a{std::stoi(m[1]),std::stoi(m[2])};
    if(a.lo< -10000000||a.hi>10000000||a.lo>=a.hi)throw std::runtime_error("Unsupported axis limits");
    std::string suffix=m[3];
    if(std::regex_search(suffix,m,std::regex(R"(resolution\s+(\d+))")))a.res=std::stoi(m[1]);
    return a;
}
inline Hardware discover(const std::string& list){
    Hardware h;
    for(size_t pos=list.find("add device ");pos!=std::string::npos;){
        auto next=list.find("add device ",pos+1);
        auto block=list.substr(pos,next-pos);pos=next;
        auto has=[&](const char* key){return block.find(key)!=std::string::npos;};
        if(has("ABS_MT_")||!has("BTN_TOUCH")||(!has("BTN_TOOL_PEN")&&!has("BTN_DIGI")))continue;
        std::smatch m;
        if(!std::regex_search(block,m,std::regex(R"(^add device \d+:\s*(/dev/input/event\d{1,6})\s)")))continue;
        std::string path=m[1];
        if(!std::regex_search(block,std::regex(R"(name:\s*"[^"\r\n]*(pen|wacom|stylus|digitizer)[^"\r\n]*")",std::regex::icase)))continue;
        Axis x=axis(block,"ABS_X"),y=axis(block,"ABS_Y"),force=axis(block,"ABS_PRESSURE");
        if(!x.span()||!y.span()||!force.span())continue;
        if(!h.node.empty())throw std::runtime_error("Multiple stylus devices. Disconnect external pens.");
        h.node=path;h.x=x;h.y=y;h.force=force;
        h.tx=axis(block,"ABS_TILT_X");h.ty=axis(block,"ABS_TILT_Y");h.distance=axis(block,"ABS_DISTANCE");
        h.button=has("BTN_STYLUS");h.eraser=has("BTN_TOOL_RUBBER");
    }
    if(h.node.empty())throw std::runtime_error("No dedicated pressure-sensitive S Pen device found");
    return h;
}
enum class Stage {usb,metadata,pen,layout,permission,profile,detected,stream,ended,failed};
inline std::string report(const Hardware& h,Stage stage,bool received){
    static constexpr const char* codes[]={"usb-unavailable","metadata-unsupported","pen-undetected","layout-unsupported","access-denied","profile-error","probe-ok","stream","stream-ended","session-error"};
    std::ostringstream s;
    s<<"SpenUSB v0.1.0-experimental\r\nResult: "<<codes[int(stage)]<<"\r\n";
    if(std::regex_match(h.model,std::regex("SM-[XTP][0-9]{3}[A-Z]{0,2}")))s<<"Product family: "<<h.model<<"\r\n";
    if(!h.node.empty()){
        s<<"Axis spans: "<<h.x.span()<<" x "<<h.y.span()<<"\r\nPressure span: "<<h.force.span()
         <<"\r\nTilt / distance / button / eraser: "<<bool(h.tx.span()&&h.ty.span())<<" / "<<bool(h.distance.span())
         <<" / "<<h.button<<" / "<<h.eraser<<"\r\n";
        if(stage>Stage::layout)s<<"Event bytes: "<<h.bytes<<"\r\n";
        if(stage>=Stage::profile)s<<"Size source: "<<std::array{"relative","reference","axis","display"}[int(h.size)]<<"\r\n";
    }
    s<<"Reports received: "<<(received?"yes":"no")<<"\r\n";
    return s.str();
}
inline std::string trim(std::string s){
    auto i=s.find_first_not_of(" \r\n\t");
    return i==s.npos?"":s.substr(i,s.find_last_not_of(" \r\n\t")-i+1);
}
template<class Read> void detect(Hardware& h,Stage& stage,Read read){
    stage=Stage::metadata;
    auto make=trim(read("getprop ro.product.manufacturer"));
    std::transform(make.begin(),make.end(),make.begin(),[](unsigned char c){return std::tolower(c);});
    if(make!="samsung")throw std::runtime_error("Samsung USB tablet required");
    h.model=trim(read("getprop ro.product.model"));
    if(!std::regex_match(h.model,std::regex("[A-Za-z0-9_.-]{2,32}")))throw std::runtime_error("Unsupported product identifier");
    stage=Stage::pen;
    auto pen=discover(read("getevent -lp"));
    pen.model=h.model;h=pen;
    stage=Stage::layout;
    std::istringstream elf(read("od -An -tu1 -j4 -N2 /system/bin/cat"));
    int cls=0,endian=0;
    if(!(elf>>cls>>endian)||endian!=1||(cls!=1&&cls!=2))throw std::runtime_error("Cannot verify binary input layout");
    h.bytes=cls==1?16:24;
    stage=Stage::permission;
    if(trim(read("test -r "+h.node+" && echo readable"))!="readable")
        throw std::runtime_error("S Pen node is not readable by ADB shell");
    h.dimensions("");
    if(h.size==SizeSource::fallback)
        h.dimensions(read("dumpsys display | grep DisplayDeviceInfo | grep 'local:' | head -1"));
    stage=Stage::detected;
}
