#include "../src/session.hpp"
#include <cstdio>
// Manual Windows integration test. Sends hover only. No click or pen contact.
static POINT penAt{},rawAt{};
static int events;
LRESULT CALLBACK observe(HWND wnd,UINT m,WPARAM w,LPARAM l){
    if(m==WM_POINTERUPDATE||m==WM_POINTERENTER){
        POINTER_INFO p{};
        if(GetPointerInfo(GET_POINTERID_WPARAM(w),&p)&&p.pointerType==PT_PEN){
            penAt=p.ptPixelLocation;rawAt=p.ptPixelLocationRaw;
            ++events;
        }
    }
    return DefWindowProc(wnd,m,w,l);
}
static void settle(){
    auto end=GetTickCount64()+100;
    while(GetTickCount64()<end){
        MSG msg;
        while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE))DispatchMessage(&msg);
        MsgWaitForMultipleObjects(0,nullptr,FALSE,10,QS_ALLINPUT);
    }
}
struct Restore{
    POINT pos{};
    Restore(){GetPhysicalCursorPos(&pos);}
    ~Restore(){SetPhysicalCursorPos(pos.x,pos.y);}
};
// Reproduce the GUI startup order. The session exists before WinMain.
Session session;
int main()try{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    Restore restore;
    auto& out=session.out;
    RECT target{0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    Settings settings;
    Hardware caps;
    session.apply(settings,target,caps);
    std::printf("Cached desktop %d x %d\n",out.width,out.height);
    auto width=out.target.right,height=out.target.bottom;
    WNDCLASS wc{};
    wc.hInstance=GetModuleHandle(nullptr);wc.lpfnWndProc=observe;
    wc.hbrBackground=(HBRUSH)GetStockObject(DKGRAY_BRUSH);
    wc.lpszClassName="SpenUSBAlignmentCheck";
    RegisterClass(&wc);
    HWND win=CreateWindowEx(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,
        "Hover check",WS_POPUP|WS_VISIBLE,width/8,height/8,width*3/4,height*3/4,nullptr,nullptr,wc.hInstance,nullptr);
    if(!win)return 2;
    std::printf("Display %ld x %ld, DPI %u\n",width,height,GetDpiForWindow(win));
    settle();
    int errors=0;
    for(int fraction:{50,35,65,50}){
        Pen p{};
        p.tool=true;p.x=14679*(100-fraction)/100;p.y=23487*fraction/100;
        settings.mode=0;session.apply(settings,target,caps);out.send(p);settle();
        POINT gaming{},writing{};
        GetPhysicalCursorPos(&gaming);
        out.mouse({width/2+95,height/2-60},false,true);settle();
        events=0;settings.mode=1;session.apply(settings,target,caps);out.send(p);settle();
        GetPhysicalCursorPos(&writing);
        std::printf("target %ld,%ld mouse %ld,%ld pen cursor %ld,%ld pen location %ld,%ld raw %ld,%ld events %d\n",
            out.last.x,out.last.y,gaming.x,gaming.y,writing.x,writing.y,penAt.x,penAt.y,rawAt.x,rawAt.y,events);
        auto aligned=[&](POINT a){return std::abs(a.x-out.last.x)<=1&&std::abs(a.y-out.last.y)<=1;};
        if(!aligned(gaming)||!events||!aligned(penAt)||!aligned(writing))++errors;
        out.release();settle();
    }
    DestroyWindow(win);
    return errors?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 2;}
