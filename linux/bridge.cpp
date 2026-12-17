#include "../src/outline.hpp"
#include <linux/uinput.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#include <iostream>
#include <memory>
#include <cerrno>

struct Adb {
    pid_t pid;
    int fd;
    Adb(const char* transport,const char* action,const std::string& command){
        int ends[2];
        if(pipe2(ends,O_CLOEXEC))throw std::runtime_error("pipe");
        pid=fork();
        if(!pid){
            dup2(ends[1],1);
            int nullfd=open("/dev/null",O_RDWR);
            dup2(nullfd,0);dup2(nullfd,2);
            execlp("adb","adb","-t",transport,action,command.c_str(),(char*)nullptr);
            _exit(127);
        }
        close(ends[1]);fd=ends[0];
        if(pid<0){close(fd);throw std::runtime_error("adb");}
    }
    ~Adb(){close(fd);kill(pid,SIGTERM);while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}}
    std::string collect(){
        std::string s;
        char buf[4096];
        for(;;){
            auto n=read(fd,buf,sizeof buf);
            if(n<=0)return s;
            s.append(buf,n);
            if(s.size()>262144)throw std::runtime_error("response");
        }
    }
};
struct Device {
    int fd=-1;
    bool ink=false;
    void opt(unsigned long request,unsigned value){
        if(ioctl(fd,request,value)<0)throw std::runtime_error("uinput");
    }
    void axis(int code,int lo,int hi,int res=0){
        opt(UI_SET_ABSBIT,code);
        uinput_abs_setup setup{};
        setup.code=code;setup.absinfo.minimum=lo;setup.absinfo.maximum=hi;setup.absinfo.resolution=res;
        if(ioctl(fd,UI_ABS_SETUP,&setup)<0)throw std::runtime_error("axis");
    }
    void create(bool writing,const Hardware& h){
        ink=writing;
        fd=open("/dev/uinput",O_WRONLY|O_CLOEXEC|O_NONBLOCK);
        if(fd<0)throw std::runtime_error("uinput");
        opt(UI_SET_EVBIT,EV_KEY);opt(UI_SET_EVBIT,EV_ABS);
        if(ink){
            for(auto key:{BTN_TOOL_PEN,BTN_TOOL_RUBBER,BTN_TOUCH,BTN_STYLUS})opt(UI_SET_KEYBIT,key);
            axis(ABS_PRESSURE,0,4095);
            if(h.tx.span()&&h.ty.span()){axis(ABS_TILT_X,-90,90);axis(ABS_TILT_Y,-90,90);}
        }else opt(UI_SET_KEYBIT,BTN_LEFT);
        axis(ABS_X,0,65535,256);axis(ABS_Y,0,65535,410);
        uinput_setup setup{};
        setup.id.bustype=BUS_VIRTUAL;setup.id.vendor=1;setup.id.product=ink?2:1;
        std::strcpy(setup.name,ink?"SpenUSB Pen":"SpenUSB Absolute Mouse");
        if(ioctl(fd,UI_DEV_SETUP,&setup)<0||ioctl(fd,UI_DEV_CREATE)<0)throw std::runtime_error("setup");
    }
    void send(Pen p,const Profile& profile,const Area& area,const Hardware& h){
        input_event events[16]{};
        int n=0;
        auto emit=[&](int t,int c,int v){auto& e=events[n++];e.type=t;e.code=c;e.value=v;};
        bool active=p.present();
        if(ink){
            emit(EV_KEY,BTN_TOUCH,active&&p.down);
            emit(EV_KEY,BTN_TOOL_PEN,active&&!p.rubber);
            emit(EV_KEY,BTN_TOOL_RUBBER,active&&p.rubber);
            emit(EV_KEY,BTN_STYLUS,active&&p.button);
            emit(EV_ABS,ABS_PRESSURE,active&&p.down?std::lround(4095*std::pow(double(p.pressure)/h.force.span(),profile.gamma)):0);
            if(h.tx.span()&&h.ty.span()){
                for(int r=0;r<profile.rotation;r+=90){int x=p.tx;p.tx=-p.ty;p.ty=x;}
                emit(EV_ABS,ABS_TILT_X,p.tx);emit(EV_ABS,ABS_TILT_Y,p.ty);
            }
        }else emit(EV_KEY,BTN_LEFT,active&&p.down&&profile.click);
        if(active){
            auto [x,y]=area.map(p.x,p.y);
            emit(EV_ABS,ABS_X,std::lround(x*65535));emit(EV_ABS,ABS_Y,std::lround(y*65535));
        }
        emit(EV_SYN,SYN_REPORT,0);
        auto bytes=ssize_t(n*sizeof(input_event));
        if(write(fd,events,bytes)!=bytes)throw std::runtime_error("write");
    }
    ~Device(){if(fd>=0){ioctl(fd,UI_DEV_DESTROY);close(fd);}}
};
int main(int argc,char** argv){
    Hardware h;
    Stage stage=Stage::usb;
    bool received=false;
    if(argc!=2||!std::regex_match(argv[1],std::regex("[0-9]{1,16}")))return 2;
    try{
        detect(h,stage,[&](std::string cmd){return Adb(argv[1],"shell",cmd).collect();});
        std::cout<<"CAP "<<h.model<<" "<<h.mmX<<" "<<h.mmY<<" "<<int(h.size)<<"\n"
                 <<report(h,stage,false)<<"READY"<<std::endl;
        Outline outline;
        Profile profile;
        Area area;
        std::unique_ptr<Device> device;
        auto configure=[&](std::string line){
            std::istringstream s(line);
            int mode;
            bool draw=false,ink=false;
            Profile q;
            if(!(s>>mode>>q.rotation>>q.x>>q.y>>q.w>>q.h>>q.gamma>>q.click)||!q.valid()||mode<0||mode>2)
                throw std::runtime_error("profile");
            if(device)device->send({},profile,area,h);
            if(mode==2)device.reset();
            else if(!device||device->ink!=bool(mode)){
                device=std::make_unique<Device>();
                device->create(mode,h);
            }
            profile=q;area=q.raw();area.bind(h);
            if(s>>draw>>ink;draw){
                q.sx=h.mmX;q.sy=h.mmY;
                outline.set(argv[1],q,ink);
            }else outline.stop();
        };
        std::string line;
        if(!std::getline(std::cin,line)||line=="stop")return 0;
        stage=Stage::profile;
        configure(line);
        Adb pipe(argv[1],"exec-out","/system/bin/cat "+h.node);
        Decoder decoder{h};
        stage=Stage::stream;
        std::cout<<"CONNECTED"<<std::endl;
        auto release=[&]{if(device)device->send({},profile,area,h);};
        pollfd fds[]={{0,POLLIN,0},{pipe.fd,POLLIN,0}};
        for(;;){
            int rc=poll(fds,2,-1);
            if(rc<0&&errno==EINTR)continue;
            if(rc<0)throw std::runtime_error("poll");
            if(fds[0].revents){
                if(!std::getline(std::cin,line)||line=="stop"){release();break;}
                configure(line);
            }
            if(fds[1].revents){
                char buf[8192];
                auto n=read(pipe.fd,buf,sizeof buf);
                if(n<=0){release();stage=Stage::ended;break;}
                decoder.feed(buf,n,[&](Pen p,long long){
                    received=true;
                    if(device)device->send(p,profile,area,h);
                });
            }
        }
        std::cout<<report(h,stage,received);
        return stage==Stage::ended?1:0;
    }catch(...){
        if(stage==Stage::stream)stage=Stage::failed;
        std::cout<<report(h,stage,received);
        return 1;
    }
}
