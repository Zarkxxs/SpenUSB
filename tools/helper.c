#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <sys/ioctl.h>
int main(int argc,char **argv){
    if(argc!=2) return 1;
    int fd=open(argv[1],O_RDONLY);
    char name[128]={0};
    if(fd<0 || ioctl(fd,EVIOCGNAME(sizeof name),name)<0 || strcmp(name,"sec_e-pen")) return 2;
    struct input_event e[64], report={0};
    _Static_assert(sizeof(report)==24,"arm64");
    alarm(90);
    for(;;){
        ssize_t n=read(fd,e,sizeof e);
        if(n<=0 || n%sizeof(report)) return 3;
        for(unsigned i=0;i<n/sizeof(report);++i){
            if(e[i].type==EV_SYN){
                report.time=e[i].time;
                report.code=e[i].code;
                if(write(1,&report,sizeof report)!=sizeof report) return 4;
            }else if(e[i].type==EV_ABS){
                unsigned v=e[i].value;
                if(e[i].code==ABS_X) report.value=(report.value&0xffff0000u)|(v&65535);
                if(e[i].code==ABS_Y) report.value=(report.value&65535)|(v<<16);
            }
        }
    }
}
