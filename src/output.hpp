#pragma once
#include <windows.h>
#include "core.hpp"
struct Output {
    Area game,writing;
    bool ink=false,click=false,held=false,hover=false,contact=false;
    double gamma=1,invPressure=1./4095;
    bool tilt=true;
    void bind(const Hardware& h){
        // The GUI session exists before WinMain enables DPI awareness. Read the
        // virtual desktop here, in the same pixel space as the selected monitor.
        desktop.left=GetSystemMetrics(SM_XVIRTUALSCREEN);
        desktop.top=GetSystemMetrics(SM_YVIRTUALSCREEN);
        width=GetSystemMetrics(SM_CXVIRTUALSCREEN);
        height=GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if(width<=0||height<=0)throw std::runtime_error("Invalid virtual desktop");
        game.bind(h);writing.bind(h);
        invPressure=1./h.force.span();tilt=h.tx.span()&&h.ty.span();
    }
    POINT last{};
    RECT desktop{},target{};
    int width=0,height=0;
    decltype(&CreateSyntheticPointerDevice) fnCreateSyntheticPointerDevice=reinterpret_cast<decltype(&CreateSyntheticPointerDevice)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"CreateSyntheticPointerDevice"));
    decltype(&InjectSyntheticPointerInput) fnInjectSyntheticPointerInput=reinterpret_cast<decltype(&InjectSyntheticPointerInput)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"InjectSyntheticPointerInput"));
    decltype(&DestroySyntheticPointerDevice) fnDestroySyntheticPointerDevice=reinterpret_cast<decltype(&DestroySyntheticPointerDevice)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"DestroySyntheticPointerDevice"));
    HSYNTHETICPOINTERDEVICE device=nullptr;
    void mouse(POINT pt,bool down,bool move){
        INPUT in{};
        in.type=INPUT_MOUSE;
        auto& m=in.mi;
        if(move){
            m.dx=LONG((pt.x-desktop.left+.5)*65536/width);
            m.dy=LONG((pt.y-desktop.top+.5)*65536/height);
            m.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_MOVE_NOCOALESCE|MOUSEEVENTF_VIRTUALDESK;
        }
        if(held!=down) m.dwFlags|=down?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP;
        if(!SendInput(1,&in,sizeof in)) throw std::runtime_error("Mouse injection failed");
        held=down;
    }
    void stylus(POINT pt,Pen p,bool range){
        if(!fnCreateSyntheticPointerDevice||!fnInjectSyntheticPointerInput||!fnDestroySyntheticPointerDevice) throw std::runtime_error("Pen API unavailable");
        if(!device) device=fnCreateSyntheticPointerDevice(PT_PEN,1,POINTER_FEEDBACK_NONE);
        POINTER_TYPE_INFO info{};
        info.type=PT_PEN;
        auto& pen=info.penInfo;
        auto& pi=pen.pointerInfo;
        pi.pointerType=PT_PEN;pi.pointerId=1;pi.ptPixelLocation=pt;
        pi.pointerFlags=POINTER_FLAG_PRIMARY|(range?POINTER_FLAG_INRANGE:0)|
            (p.down?POINTER_FLAG_INCONTACT:0)|
            (contact==p.down?POINTER_FLAG_UPDATE:p.down?POINTER_FLAG_DOWN:POINTER_FLAG_UP);
        if(p.down) pi.pointerFlags|=POINTER_FLAG_FIRSTBUTTON;
        pen.penMask=PEN_MASK_PRESSURE|(tilt?(PEN_MASK_TILT_X|PEN_MASK_TILT_Y):0);
        pen.pressure=p.down?pressure(p.pressure,gamma,invPressure):0;
        pen.penFlags=(p.button?PEN_FLAG_BARREL:0)|(p.rubber?PEN_FLAG_ERASER|PEN_FLAG_INVERTED:0);
        pen.tiltX=p.tx;pen.tiltY=p.ty;
        for(int i=0;i<writing.rotation;i+=90){
            auto x=pen.tiltX;pen.tiltX=-pen.tiltY;pen.tiltY=x;
        }
        if(!device||!fnInjectSyntheticPointerInput(device,&info,1))
            throw std::runtime_error("Pen injection failed "+std::to_string(GetLastError()));
        hover=range;contact=p.down;
    }
    void release(){
        if(held) mouse(last,false,false);
        if(contact) stylus(last,{},true);
        if(hover) stylus(last,{},false);
    }
    void send(Pen p){
        if(!p.present()){release();return;}
        auto [x,y]=(ink?writing:game).map(p.x,p.y);
        last={target.left+std::lround(x*(target.right-target.left-1)),
              target.top+std::lround(y*(target.bottom-target.top-1))};
        if(ink) stylus(last,p,true);
        else mouse(last,click&&p.down,true);
    }
    ~Output(){
        try{release();}catch(...){}
        if(device) fnDestroySyntheticPointerDevice(device);
    }
};
