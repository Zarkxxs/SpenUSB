#pragma once
#include "identity.hpp"
#include <windows.h>
#include <string>
#include <stdexcept>
struct Stream {
    HANDLE readEnd{},process{};
    Stream(std::string args,std::string selector="-d"){
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        HANDLE writer;
        if(!CreatePipe(&readEnd,&writer,&sa,0)) throw std::runtime_error("Pipe failed");
        SetHandleInformation(readEnd,HANDLE_FLAG_INHERIT,0);
        STARTUPINFOA si{sizeof(si)};
        si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdOutput=writer;si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
        si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
        PROCESS_INFORMATION pi{};
        auto cmd="adb.exe "+selector+" "+args;
        BOOL ok=CreateProcessA(nullptr,cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
        CloseHandle(writer);
        if(!ok){CloseHandle(readEnd);throw std::runtime_error("Cannot launch adb.exe");}
        process=pi.hProcess;
        CloseHandle(pi.hThread);
    }
    void stop(){TerminateProcess(process,0);}
    ~Stream(){stop();CloseHandle(process);CloseHandle(readEnd);}
    DWORD read(char* data,DWORD size){
        DWORD n=0;
        return ReadFile(readEnd,data,size,&n,nullptr)?n:0;
    }
};
std::string query(std::string args,std::string selector){
    Stream stream(args,selector);
    char buf[4096];
    std::string s;
    while(auto n=stream.read(buf,sizeof buf)){
        s.append(buf,n);
        if(s.size()>262144) throw std::runtime_error("Unexpected ADB output");
    }
    return s;
}
