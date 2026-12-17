#pragma once
#include "core.hpp"
#include <iomanip>
#include <sstream>

struct Profile {
    // Normalized bounds in the orientation shown in the editor.
    double x=0,y=0,w=1,h=1,gamma=1;
    int rotation=270,monitor=0;
    bool lock=false,click=false;
    double sx=146.79,sy=234.87;
    double width()const{return rotation%180?sy:sx;}
    double height()const{return rotation%180?sx:sy;}
    void place(double cx,double cy){
        x=std::clamp(cx-w/2,0.,1-w);
        y=std::clamp(cy-h/2,0.,1-h);
    }
    void resize(double nw,double nh,double aspect,bool byHeight=false){
        double cx=x+w/2,cy=y+h/2;
        w=std::clamp(nw,0.01,1.);
        h=std::clamp(nh,0.01,1.);
        if(lock){
            double r=aspect*height()/width();
            w=std::min({byHeight?h*r:w,r,1.});
            h=std::min(1.,w/r);
        }
        place(cx,cy);
    }
    Area raw()const{
        switch(rotation){
        case 90:return {y,1-x-w,h,w,90};
        case 180:return {1-x-w,1-y-h,w,h,180};
        case 270:return {1-y-h,x,h,w,270};
        default:return {x,y,w,h,0};
        }
    }
    bool valid()const{
        return x>=0&&y>=0&&w>=.0001&&h>=.0001&&x+w<=1.0000001&&y+h<=1.0000001
            &&gamma>=.1&&gamma<=5&&monitor>=0&&monitor<256
            &&rotation>=0&&rotation<=270&&rotation%90==0;
    }
};
struct Settings {
    Profile profiles[2];
    int mode=0;
    std::string encode()const{
        std::ostringstream s;
        s<<std::setprecision(17)<<"SpenUSB1 "<<mode<<'\n';
        for(auto p:profiles)
            s<<p.x<<' '<<p.y<<' '<<p.w<<' '<<p.h<<' '<<p.gamma<<' '
             <<p.rotation<<' '<<p.monitor<<' '<<p.lock<<' '<<p.click<<'\n';
        return s.str();
    }
    bool decode(std::string data){
        std::istringstream s(data);
        Settings next;
        std::string version;
        if(!(s>>version>>next.mode)||version!="SpenUSB1"||next.mode<0||next.mode>1)return false;
        for(auto& p:next.profiles)
            if(!(s>>p.x>>p.y>>p.w>>p.h>>p.gamma>>p.rotation>>p.monitor>>p.lock>>p.click)||!p.valid())return false;
        *this=next;
        return true;
    }
};
