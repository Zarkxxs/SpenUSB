#include "outline.hpp"
#include "session.hpp"
#include <windowsx.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <array>
#include <cstdio>
namespace fs=std::filesystem;
constexpr COLORREF base=RGB(16,20,29),panel=RGB(26,32,44),edge=RGB(50,61,79),
    field=RGB(37,45,61),white=RGB(238,243,252),muted=RGB(166,181,204),
    mint=RGB(99,232,195),violet=RGB(184,162,255);
enum {Game=101,Write,Connect,Check,Lock,Center,Reset,Rotate,Monitor,Click,Save,
      Record,Measure,DataDirButton,Width,Height,CenterX,CenterY,Gamma,Duration,Share,Off,Guide,Mirror};
HWND win,ctl[200]{};
HFONT font,bold,title,small;
HBRUSH editBrush;
double scale=1;
int px(double n){return int(std::round(n*scale));}
RECT box(double x,double y,double w,double h){return {px(x),px(y),px(x+w),px(y+h)};}
int W(RECT r){return r.right-r.left;}
int H(RECT r){return r.bottom-r.top;}
Settings cfg;
Session session;
Outline outline;
bool displayOn=false;
int displayState=0;
Profile& p(){return cfg.profiles[cfg.mode];}
std::vector<RECT> screens;
fs::path dir,root;
Hardware selected;
std::string lastReport="Run Test first.";
bool known=false,relative=false;
double shownX(){return relative?100:cfg.profiles[cfg.mode].width();}
double shownY(){return relative?100:cfg.profiles[cfg.mode].height();}
std::string status="Disconnected",hint="Changes apply when saved";
bool updating=false,record=false,measure=false,closing=false,stopping=false,dirty=false;
bool f11=false,keyM=false,stopF12=false;
int drag=0;
POINT startPoint;
Profile original;
unsigned rate=0,previous=0;
ULONGLONG lastTick=0;
COLORREF accent(){return cfg.mode?violet:mint;}
double aspect(){auto r=screens[p().monitor];return double(W(r))/H(r);}
std::string number(double v){
    char s[48];std::snprintf(s,sizeof s,"%.2f",v);return s;
}
void redraw(){InvalidateRect(win,nullptr,FALSE);}
void invalidateButtons(){
    for(auto h:ctl)if(h)InvalidateRect(h,nullptr,FALSE);
    redraw();
}
void label(HWND h,std::string s){SetWindowTextA(h,s.c_str());}
void enable(int id,bool on){EnableWindow(ctl[id],on);}
void refresh(){
    updating=true;
    auto &q=p();
    label(ctl[Width],number(q.w*shownX()));
    label(ctl[Height],number(q.h*shownY()));
    label(ctl[CenterX],number((q.x+q.w/2)*shownX()));
    label(ctl[CenterY],number((q.y+q.h/2)*shownY()));
    label(ctl[Gamma],number(q.gamma));
    label(ctl[Rotate],std::to_string(q.rotation)+" deg   >");
    auto r=screens[q.monitor];
    label(ctl[Monitor],"#"+std::to_string(q.monitor+1)+"   "+std::to_string(W(r))+" x "+std::to_string(H(r))+(screens.size()>1?"   >":""));
    label(ctl[Lock],q.lock?"Ratio locked":"Lock ratio");
    label(ctl[Click],q.click?"Tip click on":"Tip click off");
    ShowWindow(ctl[Click],cfg.mode?SW_HIDE:SW_SHOW);
    ShowWindow(ctl[Gamma],cfg.mode?SW_SHOW:SW_HIDE);
    label(ctl[Record],record?"CSV on":"CSV off");
    label(ctl[Measure],measure?"Measure only":"Live input");
    label(ctl[Connect],session.running()?"Disconnect":measure?"Measure":"Connect");
    for(int id:{Check,Duration,Record,Measure})enable(id,!session.running());
    enable(Connect,!stopping);
    for(int id:{Save,Game,Write,Width,Height,CenterX,CenterY,Click,Gamma,Lock,Reset,Center,Rotate,Monitor})
        enable(id,known&&(!session.running()||session.connected));
    enable(Share,!session.running());
    enable(Mirror,false);
    updating=false;
    invalidateButtons();
}
double value(int id,double lo,double hi){
    char buf[40]{};
    GetWindowTextA(ctl[id],buf,sizeof buf);
    char* end;
    double n=std::strtod(buf,&end);
    if(end==buf||*end||!(n>=lo&&n<=hi))throw std::runtime_error("Check highlighted field");
    return n;
}
int edited=0;
bool commit(){
    if(!edited)return true;
    int id=edited;
    auto &q=p();
    try{
        if(id==Width||id==Height){
            double size=id==Width?shownX():shownY();
            double n=value(id,size*.01,size)/size;
            q.resize(id==Width?n:q.w,id==Height?n:q.h,aspect(),id==Height);
        }else if(id==CenterX||id==CenterY){
            double size=id==CenterX?shownX():shownY();
            double n=value(id,0,size)/size;
            q.place(id==CenterX?n:q.x+q.w/2,id==CenterY?n:q.y+q.h/2);
        }else if(id==Gamma)q.gamma=value(id,.1,5);
        edited=0;dirty=true;hint="Unsaved changes";refresh();return true;
    }catch(...){
        edited=0;
        refresh();
        hint=id==Gamma?"Gamma must be 0.1 to 5":"Invalid size or center. Previous value restored.";
        redraw();return false;
    }
}
void persist(){
    if(!known)return;
    fs::create_directories(dir);
    auto temp=dir/"profiles.tmp";
    std::ofstream f(temp);
    f<<cfg.encode();f.close();
    if(!f||!MoveFileExW(temp.c_str(),(dir/"profiles.cfg").c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot save profiles");
}
void showArea(){
    if(displayOn&&session.connected&&!stopping)
        outline.set(session.target.selector.substr(3),p(),cfg.mode);
    else outline.stop();
}
void save(){
    persist();
    session.apply(cfg,screens[p().monitor],selected);
    if(session.connected)showArea();
    dirty=false;hint="Profiles saved";refresh();
}
void toggle(int mode){
    if(!commit())return;
    int old=cfg.mode;
    cfg.mode=mode;
    try{save();}catch(...){cfg.mode=old;refresh();throw;}
}
void stop(){
    if(!session.running()||stopping)return;
    stopping=true;status="Stopping...";KillTimer(win,2);
    session.stop();outline.stop();refresh();
}
bool activateTablet(){
    if(stopping||closing)return false;
    const auto& h=session.hardware;
    auto folder=root/session.target.key;
    Settings next;
    auto path=folder/"profiles.cfg";
    bool migrate=h.reference()&&!fs::exists(path)&&fs::exists(root/"profiles.cfg")&&!fs::exists(root/"legacy-imported");
    if(migrate)path=root/"profiles.cfg";
    if(fs::exists(path)){
        std::ifstream f(path);
        std::string data((std::istreambuf_iterator<char>(f)),{});
        if(!next.decode(data))throw std::runtime_error("Invalid saved profile. Back up and repair profiles.cfg.");
    }
    for(auto& q:next.profiles){
        q.sx=h.mmX;q.sy=h.mmY;
        if(q.monitor>=int(screens.size()))q.monitor=0;
        RECT r=screens[q.monitor];
        if(q.lock)q.resize(q.w,q.h,double(W(r))/H(r));
    }
    cfg=next;selected=h;dir=folder;known=true;
    relative=h.size==SizeSource::fallback;
    save();
    if(migrate)std::ofstream(root/"legacy-imported")<<"1";
    hint="Tablet profiles loaded";
    redraw();
    return true;
}
void shareReport(){
    std::string preview=lastReport+"\r\nCopy this text and open github.com/Zarkxxs/sPentoWin/issues?\r\n"
        "GitHub issues may be public. Paste and submit only if you choose.\r\n"
        "Do not attach CSV files, raw ADB output or profiles.";
    if(MessageBoxA(win,preview.c_str(),"Review experimental compatibility report",MB_OKCANCEL|MB_DEFBUTTON2)!=IDOK)return;
    auto mem=GlobalAlloc(GMEM_MOVEABLE,lastReport.size()+1);
    auto data=mem?GlobalLock(mem):nullptr;
    if(!data){if(mem)GlobalFree(mem);throw std::runtime_error("Could not prepare clipboard");}
    std::memcpy(data,lastReport.c_str(),lastReport.size()+1);GlobalUnlock(mem);
    if(!OpenClipboard(win)){GlobalFree(mem);throw std::runtime_error("Clipboard busy");}
    bool copied=EmptyClipboard()&&SetClipboardData(CF_TEXT,mem);
    CloseClipboard();
    if(!copied){GlobalFree(mem);throw std::runtime_error("Clipboard unavailable");}
    if(INT_PTR(ShellExecuteW(win,L"open",L"https://github.com/Zarkxxs/sPentoWin/issues",nullptr,nullptr,SW_SHOWNORMAL))<=32)
        throw std::runtime_error("Report copied. Open github.com/Zarkxxs/sPentoWin/issues manually.");
}
void action(int id){
    if(id==Connect&&session.running()){stop();return;}
    if(!commit())return;
    auto &q=p();
    switch(id){
    case Share:shareReport();return;
    case Off:case Guide:
        if(dirty&&session.connected)save();
        displayOn=id==Guide;
        showArea();refresh();return;
    case Game:case Write:toggle(id==Write);return;
    case Connect:case Check:{
        int seconds=0;
        if(id==Connect){
            try{seconds=int(value(Duration,0,3600));}
            catch(...){throw std::runtime_error("Duration must be 0 to 3600 seconds");}
        }
        if(known&&dirty)save();
        previous=rate=0;lastTick=GetTickCount64();
        session.start(win,id==Check,measure,root,record);
        status=id==Check?"Checking USB...":"Connecting...";
        if(seconds)SetTimer(win,2,seconds*1000,nullptr);
        break;
    }
    case DataDirButton:fs::create_directories(dir);ShellExecuteW(win,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);return;
    case Save:save();return;
    case Measure:measure=!measure;break;
    case Record:record=!record;break;
    case Center:q.place(.5,.5);break;
    case Reset:q.w=q.h=1;q.x=q.y=0;q.resize(1,1,aspect());break;
    case Lock:q.lock=!q.lock;q.resize(q.w,q.h,aspect());break;
    case Rotate:{
        double oldW=q.w*q.width(),oldH=q.h*q.height();
        q.rotation=(q.rotation+90)%360;
        if(q.w!=1||q.h!=1)q.resize(oldW/q.width(),oldH/q.height(),aspect());
        else q.resize(1,1,aspect());
        break;
    }
    case Monitor:q.monitor=(q.monitor+1)%screens.size();q.resize(q.w,q.h,aspect());break;
    case Click:q.click=!q.click;break;
    default:return;
    }
    if(id>=Lock&&id<=Click){dirty=true;hint="Unsaved changes";}
    refresh();
}
RECT tablet(){
    double k=std::min(476./p().width(),300./p().height());
    double w=p().width()*k,h=p().height()*k;
    return box(298-w/2,318-h/2,w,h);
}
RECT selection(){
    auto r=tablet();
    auto &a=p();
    return {r.left+LONG(std::round(W(r)*a.x)),r.top+LONG(std::round(H(r)*a.y)),
            r.left+LONG(std::round(W(r)*(a.x+a.w))),r.top+LONG(std::round(H(r)*(a.y+a.h)))};
}
void fill(HDC d,RECT r,COLORREF c,int radius=0,COLORREF stroke=0){
    SetDCBrushColor(d,c);SetDCPenColor(d,stroke?stroke:c);
    auto b=SelectObject(d,GetStockObject(DC_BRUSH)),pen=SelectObject(d,GetStockObject(DC_PEN));
    RoundRect(d,r.left,r.top,r.right,r.bottom,px(radius),px(radius));
    SelectObject(d,b);SelectObject(d,pen);
}
void text(HDC d,RECT r,std::string s,HFONT f,COLORREF c,bool center=false){
    auto old=SelectObject(d,f);SetBkMode(d,TRANSPARENT);SetTextColor(d,c);
    DrawTextA(d,s.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(center?DT_CENTER:0));
    SelectObject(d,old);
}
void button(DRAWITEMSTRUCT& b){
    int id=b.CtlID;
    bool selected=(id==Guide&&displayOn)||(id==Off&&!displayOn)||(id==Game&&!cfg.mode)||(id==Write&&cfg.mode)||(id==Lock&&p().lock)
        ||(id==Click&&p().click)||(id==Record&&record)||(id==Measure&&measure);
    bool primary=id==Connect||id==Save;
    bool off=b.itemState&ODS_DISABLED;
    COLORREF c=primary?accent():selected?RGB(42,60,72):field;
    fill(b.hDC,b.rcItem,panel);
    fill(b.hDC,b.rcItem,off?base:(b.itemState&ODS_SELECTED)?edge:c,12,(b.itemState&ODS_FOCUS)||selected?accent():0);
    char buf[128];GetWindowTextA(b.hwndItem,buf,sizeof buf);
    text(b.hDC,b.rcItem,buf,bold,off?muted:primary&&!(b.itemState&ODS_SELECTED)?base:selected?accent():white,true);
}

void paint(HDC d){
    auto t=[&](int x,int y,int w,std::string s,HFONT f=nullptr,COLORREF c=muted,int h=22){
        text(d,box(x,y,w,h),s,f?f:font,c);
    };
    fill(d,box(0,0,940,698),base);
    fill(d,box(24,21,8,34),accent(),8);
    t(45,17,145,"SpenUSB",title,white,38);
    t(189,25,169,known?selected.model:"Experimental",font);
    fill(d,box(364,32,9,9),session.connected?mint:muted,9);
    t(382,25,300,status,font,white);
    if(session.connected)t(673,25,84,std::to_string(rate)+" Hz",bold,accent());
    fill(d,box(24,78,548,464),panel,22);
    fill(d,box(588,78,328,464),panel,22);
    fill(d,box(24,556,892,60),panel,18);
    t(46,98,240,"Active area",bold,white);
    t(46,123,500,!known?"Waiting for a Samsung S Pen tablet":relative?"Physical size unavailable   /   Percentage mode":"Estimated surface   "+number(shownX())+" x "+number(shownY())+" mm",small);
    auto r=tablet(),a=selection();
    RECT frame=r;InflateRect(&frame,px(7),px(7));
    fill(d,frame,field,16,edge);
    fill(d,r,base,6);
    for(int i=1;i<8;++i){
        int x=r.left+i*W(r)/8,y=r.top+i*H(r)/8;
        fill(d,{x,r.top,x+1,r.bottom},edge);
        fill(d,{r.left,y,r.right,y+1},edge);
    }
    fill(d,a,cfg.mode?RGB(52,46,83):RGB(24,67,69),5,accent());
    int cx=(a.left+a.right)/2,cy=(a.top+a.bottom)/2;
    fill(d,{cx-px(7),cy,cx+px(7),cy+1},accent());
    fill(d,{cx,cy-px(7),cx+1,cy+px(7)},accent());
    if(W(a)>px(142)&&H(a)>px(70))
        text(d,{a.left,cy+px(11),a.right,cy+px(34)},known?number(p().w*shownX())+" x "+number(p().h*shownY())+(relative?" %":" mm"):"Run Test to detect",bold,accent(),true);
    fill(d,{a.right-px(6),a.bottom-px(6),a.right+px(6),a.bottom+px(6)},accent(),4);
    t(45,490,280,"Drag to move or pull the corner to resize",small);
    t(608,153,134,relative?"Width (%)":"Width (mm)");t(760,153,136,relative?"Height (%)":"Height (mm)");
    t(608,224,134,relative?"Center X (%)":"Center X (mm)");t(760,224,136,relative?"Center Y (%)":"Center Y (mm)");
    t(608,293,117,p().rotation%180?"Landscape":"Portrait");t(726,293,165,"Monitor");
    if(cfg.mode)t(608,371,176,"Pressure gamma",font,white);
    else t(608,371,148,"Mouse output",font,white);
    t(608,412,290,hint,small,dirty?accent():muted);
    std::string keys="Switch   ";
    if(f11)keys+="Ctrl+Alt+F11";
    if(keyM)keys+=f11?"  /  M":"Ctrl+Alt+M";
    if(!keyM&&!f11)keys+="Use tabs";
    t(608,494,290,keys,small);
    t(608,513,290,stopF12?"Emergency stop   Ctrl+Alt+F12":"Emergency stop   Ctrl+Alt+End",small);
    fill(d,box(24,625,892,56),panel,18);
    t(42,642,128,"Tablet display",bold,white);
    std::string help=!displayOn?"Tablet stays unchanged":!session.connected?"Opens on connect":displayState<0?"Outline unavailable. Retry Off / Outline.":displayState==2?"Tap with a finger for fullscreen":"Opening guide...";
    t(618,642,286,help,small);
    t(315,575,135,"Stop after (s)");
    t(515,575,123,"0 = unlimited",small);
}
void make(int id,int x,int y,int w,int h,const char* name=nullptr){
    bool edit=!name;
    auto hwnd=CreateWindowExA(0,edit?"EDIT":"BUTTON",edit?"0":name,WS_CHILD|WS_VISIBLE|WS_TABSTOP|
        (edit?ES_CENTER|ES_AUTOHSCROLL:BS_OWNERDRAW),px(x),px(y),px(w),px(h),win,HMENU(INT_PTR(id)),nullptr,nullptr);
    if(!hwnd)throw std::runtime_error("Control creation failed");
    ctl[id]=hwnd;
    SendMessage(hwnd,WM_SETFONT,WPARAM(edit?font:bold),TRUE);
    if(edit)SendMessage(hwnd,EM_SETLIMITTEXT,12,0);
}
void setup(){
    auto face=[](int h,int weight){return CreateFontA(-px(h),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Segoe UI");};
    font=face(16,400);bold=face(15,600);small=face(13,400);title=face(28,700);
    editBrush=CreateSolidBrush(field);
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR,HDC,LPRECT rc,LPARAM ptr)->BOOL{
        reinterpret_cast<std::vector<RECT>*>(ptr)->push_back(*rc);return TRUE;
    },LPARAM(&screens));
    if(screens.empty())throw std::runtime_error("No monitor detected");
    wchar_t path[MAX_PATH];
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,path)))throw std::runtime_error("No local app data folder");
    root=dir=fs::path(path)/L"SpenUSB";
    hint="Test or connect to load profiles";
    make(Check,752,19,58,36,"Test");make(Connect,818,19,98,36,"Connect");
    make(Game,608,96,139,41,"Gaming");make(Write,757,96,139,41,"Writing");
    make(Width,608,180,136,29);make(Height,760,180,136,29);
    make(CenterX,608,250,136,29);make(CenterY,760,250,136,29);
    make(Rotate,608,319,108,33,"");make(Monitor,726,319,170,33,"");
    make(Click,760,364,136,36,"");make(Gamma,785,368,111,29);
    make(Save,608,443,288,42,"Save and apply");
    make(Lock,411,96,138,35,"");make(Center,341,486,97,34,"Center");make(Reset,448,486,101,34,"Full area");
    make(Measure,42,569,132,34,"");make(Record,185,569,108,34,"");
    make(Off,175,636,74,34,"Off");make(Guide,258,636,153,34,"Active outline");make(Mirror,420,636,175,34,"Mirror (coming later)");
    make(Duration,431,572,72,28);make(DataDirButton,620,569,125,34,"Profiles folder");make(Share,755,569,141,34,"Share report");
    refresh();
}
void pointer(UINT msg,POINT pos){
    if(!known||(session.running()&&!session.connected))return;
    auto r=tablet(),a=selection();
    if(msg==WM_LBUTTONDOWN){
        SetFocus(win);
        a=selection();
        bool handle=std::abs(pos.x-a.right)<=px(9)&&std::abs(pos.y-a.bottom)<=px(9);
        if(!handle&&!PtInRect(&r,pos))return;
        drag=handle?2:1;
        if(!handle&&!PtInRect(&a,pos)){
            p().place(double(pos.x-r.left)/W(r),double(pos.y-r.top)/H(r));
            dirty=true;hint="Unsaved changes";refresh();
        }
        original=p();startPoint=pos;SetCapture(win);
    }else if(msg==WM_LBUTTONUP){drag=0;ReleaseCapture();}
    else if(drag){
        double dx=double(pos.x-startPoint.x)/W(r),dy=double(pos.y-startPoint.y)/H(r);
        auto& q=p();q=original;
        if(drag==1)q.place(q.x+q.w/2+dx,q.y+q.h/2+dy);
        else{
            double nw=std::min(q.w+dx,1-q.x),nh=std::min(q.h+dy,1-q.y);
            if(q.lock)nw=std::min(nw,(1-q.y)*aspect()*q.height()/q.width());
            q.resize(nw,nh,aspect());
            q.place(original.x+q.w/2,original.y+q.h/2);
        }
        dirty=true;hint="Unsaved changes";refresh();
    }
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)try{
    switch(msg){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;auto d=BeginPaint(hwnd,&ps);
        auto mem=CreateCompatibleDC(d);
        auto bmp=CreateCompatibleBitmap(d,px(940),px(698));auto old=SelectObject(mem,bmp);
        paint(mem);BitBlt(d,0,0,px(940),px(698),mem,0,0,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(hwnd,&ps);return 0;
    }
    case WM_DRAWITEM:button(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor(HDC(wp),white);SetBkColor(HDC(wp),field);return LRESULT(editBrush);
    case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_MOUSEMOVE:
        pointer(msg,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});return 0;
    case WM_CAPTURECHANGED:drag=0;return 0;
    case WM_COMMAND:{
        if(updating)return 0;
        int id=LOWORD(wp),event=HIWORD(wp);
        if(event==EN_CHANGE&&id>=Width&&id<=Gamma)edited=id;
        if(event==EN_KILLFOCUS&&id==edited)commit();
        if(event==BN_CLICKED)action(id);
        return 0;
    }
    case WM_HOTKEY:
        if(wp==1)stop();
        else if(known&&(!session.running()||session.connected)&&!closing&&!stopping)toggle(1-cfg.mode);
        return 0;
    case WM_TIMER:
        if(displayState!=outline.state){displayState=outline.state;redraw();}
        if(wp==2)stop();
        else if(session.connected){
            auto now=GetTickCount64();unsigned n=session.reports;
            if(now>lastTick)rate=unsigned((n-previous)*1000ULL/(now-lastTick));
            previous=n;lastTick=now;
            auto header=box(340,10,404,48);InvalidateRect(win,&header,FALSE);
        }
        return 0;
    case Session::identified:return activateTablet();
    case Session::ready:
        if(!stopping){status=(measure?"Measuring  /  ":"Connected  /  ")+session.hardware.node;showArea();refresh();}
        return 0;
    case Session::done:
        outline.stop();session.worker.join();KillTimer(hwnd,2);stopping=false;
        lastReport=report(session.hardware,session.stage,session.reports>0);
        status=session.result;refresh();
        if(closing)DestroyWindow(hwnd);
        else if(status.size()>35)MessageBoxA(hwnd,status.c_str(),"SpenUSB",MB_OK);
        return 0;
    case WM_CLOSE:
        if(closing)return 0;
        commit();
        if(dirty){
            int choice=MessageBoxA(hwnd,"Save profile changes before closing?","SpenUSB",MB_YESNOCANCEL);
            if(choice==IDCANCEL)return 0;
            if(choice==IDYES)persist();
        }
        if(session.running()){closing=true;stop();}
        else DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}catch(const std::exception& e){MessageBoxA(hwnd,e.what(),"SpenUSB",MB_ICONERROR);return 0;}

int WINAPI WinMain(HINSTANCE app,HINSTANCE,LPSTR args,int show)try{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    RECT work;SystemParametersInfo(SPI_GETWORKAREA,0,&work,0);
    scale=std::min({GetDpiForSystem()/96.,(W(work)-20)/940.,(H(work)-55)/698.});
    WNDCLASSA wc{};wc.lpfnWndProc=proc;wc.hInstance=app;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.lpszClassName="SpenUSB.Settings";RegisterClassA(&wc);
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT bounds=box(0,0,940,698);AdjustWindowRect(&bounds,style,FALSE);
    win=CreateWindowA(wc.lpszClassName,"SpenUSB   /   Experimental tablet settings",style,
        work.left+(W(work)-W(bounds))/2,work.top+(H(work)-H(bounds))/2,W(bounds),H(bounds),
        nullptr,nullptr,app,nullptr);
    if(!win)throw std::runtime_error("Could not create settings window");
    BOOL dark=TRUE;DwmSetWindowAttribute(win,20,&dark,sizeof dark);
    constexpr UINT mods=MOD_CONTROL|MOD_ALT|MOD_NOREPEAT;
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\SpenUSB_Settings");
    if(!instance||GetLastError()==ERROR_ALREADY_EXISTS)throw std::runtime_error("SpenUSB is already open.");
    stopF12=RegisterHotKey(win,1,mods,VK_F12);
    if(!stopF12&&!RegisterHotKey(win,1,mods,VK_END))
        throw std::runtime_error("Emergency shortcuts unavailable. Win32 error "+std::to_string(GetLastError()));
    f11=RegisterHotKey(win,2,mods,VK_F11);
    keyM=RegisterHotKey(win,3,mods,'M');
    setup();
    SetTimer(win,1,1000,nullptr);
    ShowWindow(win,show);UpdateWindow(win);
    PostMessage(win,WM_COMMAND,Check,0);
    MSG msg;
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN&&msg.wParam=='A'&&(GetKeyState(VK_CONTROL)&0x8000)
            &&GetDlgCtrlID(msg.hwnd)>=Width&&GetDlgCtrlID(msg.hwnd)<=Duration){
            SendMessage(msg.hwnd,EM_SETSEL,0,-1);continue;
        }
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN&&edited){commit();SetFocus(win);continue;}
        if(!IsDialogMessage(win,&msg)){TranslateMessage(&msg);DispatchMessage(&msg);}
    }
    return 0;
}catch(const std::exception& e){MessageBoxA(nullptr,e.what(),"SpenUSB",MB_ICONERROR);return 1;}
