#ifdef _WIN32
#include "../src/identity.hpp"
#endif
#include "../src/core.hpp"
#include "../src/profile.hpp"
#define CHECK(test) if(!(test))return __LINE__
int main(){
    std::string device="add device 1: /dev/input/event12\n  name: \"Wacom Stylus\"\nBTN_TOUCH BTN_TOOL_PEN\n"
        "ABS_X : value 333, min -100, max 19900, fuzz 0, resolution 100\n"
        "ABS_Y : value 222, min 10, max 12010, fuzz 0, resolution 100\n"
        "ABS_PRESSURE : value 0, min 0, max 8191, fuzz 0\n";
    auto h=discover("add device 2: /dev/input/event1\nname: \"touch pen\"\nABS_MT_POSITION_X\n"+device);
    h.dimensions("");
    CHECK(h.node=="/dev/input/event12"&&h.mmX==200&&h.mmY==120&&!h.tx.span());
    for(auto bad:{device+device,device+"ABS_MT_POSITION_X",std::string("keyboard")}){
        try{discover(bad);return 1;}catch(std::runtime_error&){}
    }
    h.x.res=h.y.res=0;
    h.dimensions("1440 x 2304, modeId 1, 248.816 x 249.028 dpi");
    CHECK(h.size==SizeSource::display&&h.mmX>234&&h.mmX<236);
    h.dimensions("");
    CHECK(h.size==SizeSource::fallback);
    h.model="SM-X510\nPRIVATE";
    auto clean=report(h,Stage::detected,false);
    CHECK(clean.find("PRIVATE")==std::string::npos&&clean.find("event12")==std::string::npos&&clean.find("333")==std::string::npos);
    h.bytes=16;
    struct Compact {int32_t sec,us;uint16_t type,code;int32_t v;} compact[]={
        {1,2,1,320,1},{1,2,3,0,-100},{1,2,3,1,12010},{1,2,3,24,8191},{1,2,0,0,0}};
    Decoder shortDecoder{h};
    int matches=0;
    for(size_t i=0;i<sizeof(compact);i++)
        shortDecoder.feed((char*)compact+i,1,[&](Pen p,int64_t t){
            if(p.present()&&p.x==0&&p.y==12000&&p.pressure==8191&&t==1000002)matches++;
        });
    CHECK(matches==1);
    Area bound;bound.bind(h);
    CHECK(bound.map(20000,12000)==std::make_pair(1.,0.));
#ifdef _WIN32
    auto target=identify("SAMPLE_A","SAMPLE_A device product:test transport_id:34");
    CHECK(target.selector=="-t 34"&&target.key==profileKey("SAMPLE_A")&&target.key!=profileKey("SAMPLE_B"));
#endif
    Event events[]={{1,0,1,320,1},{1,0,3,0,50},{1,0,3,1,90},{1,0,0,0,0},
        {1,1,1,330,1},{1,1,3,24,4095},{1,1,0,0,0},{1,2,1,330,0},{1,2,0,0,0}};
    for(size_t chunk=1;chunk<=sizeof events;chunk++){
        Decoder d;
        int n=0;
        bool ok=true;
        for(size_t i=0;i<sizeof events;i+=chunk)
            d.feed((char*)events+i,std::min(chunk,sizeof(events)-i),[&](Pen p,int64_t t){
                ok&=p.present()&&p.x==50&&p.y==90&&p.down==(n==1)&&t==1000000+n;
                n++;
            });
        CHECK(n==3&&ok);
    }
    for(Event e:{Event{1,0,0,3,0},Event{1,0,3,0,-1},Event{1,1000000,0,0,0}}){
        try{Decoder{}.feed((char*)&e,24,[](Pen,int64_t){});return 1;}catch(std::runtime_error&){}
    }
    Area a;
    CHECK(a.map(0,0)==std::make_pair(0.,1.));
    CHECK(a.map(14679,23487)==std::make_pair(1.,0.));
    CHECK(a.map(14679,0)==std::make_pair(0.,0.));
    CHECK(a.map(0,23487)==std::make_pair(1.,1.));
    a.rotation=90;
    CHECK(a.map(0,0)==std::make_pair(1.,0.));
    a.lock(16./9);
    CHECK(std::abs(a.h*23487/(a.w*14679)-16./9)<1e-8);
    CHECK(pressure(4095,2)==1024&&pressure(0,1)==0);
    Settings cfg;
    cfg.mode=1;
    auto& game=cfg.profiles[0];
    auto& ink=cfg.profiles[1];
    ink.gamma=1.8;
    game.click=true;
    game.lock=true;
    for(int rotation:{0,90,180,270}){
        game.rotation=rotation;
        game.resize(80/game.width(),1,16./9);
        game.place(.4,.6);
        CHECK(std::abs(game.w*game.width()-80)<1e-8);
        CHECK(std::abs(game.h*game.height()-45)<1e-8);
        auto raw=game.raw();
        for(double u:{0.,.25,1.})for(double v:{0.,.75,1.}){
            double x=game.x+game.w*u,y=game.y+game.h*v;
            double a=rotation==90?y:rotation==180?1-x:rotation==270?1-y:x;
            double b=rotation==90?1-x:rotation==180?1-y:rotation==270?x:y;
            auto [sx,sy]=raw.map(a*14679,b*23487);
            CHECK(std::abs(sx-u)<1e-8&&std::abs(sy-v)<1e-8);
        }
    }
    Settings restored;
    CHECK(restored.decode(cfg.encode())&&restored.encode()==cfg.encode());
    CHECK(restored.profiles[1].w==1&&restored.profiles[0].click);
    CHECK(!restored.decode("SpenUSB1 3")&&!restored.decode("SpenUSB1 0 0 0 -1"));
    CHECK(restored.encode()==cfg.encode());
    // Center in the oriented editor must map to the monitor midpoint, even
    // for an offset, aspect-locked rectangle or a monitor left of primary.
    for(int angle:{0,90,180,270}){
        Profile q;
        q.rotation=angle;q.lock=true;
        q.resize(.57310924369747895,.51,1920./1080);
        for(auto c:{.5,.42}){
            q.place(c,c);
            Area mapped=q.raw();
            auto [u,v]=mapped.map((mapped.x+mapped.w/2)*14679,(mapped.y+mapped.h/2)*23487);
            CHECK(std::abs(u-.5)<1e-12&&std::abs(v-.5)<1e-12);
            for(int left:{-1920,0,1920}){
                auto pixel=left+std::lround(1919*u);
                CHECK(std::abs(pixel-left-960)<=1);
            }
        }
    }
    game.place(-3,2);
    CHECK(game.x==0&&game.valid());
}
