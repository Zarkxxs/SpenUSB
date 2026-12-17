#pragma once
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#else
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/random.h>
#include <sys/wait.h>
#include <spawn.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#endif
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <vector>
#include "profile.hpp"
#include "outline_page.hpp"

inline std::string outlineData(const Profile& q,bool ink){
    std::ostringstream s;
    s<<std::setprecision(16)<<'['<<q.x<<','<<q.y<<','<<q.w<<','<<q.h<<','
     <<q.width()/q.height()<<','<<int(ink)<<']';
    return s.str();
}

// Separate from the input thread. Only geometry and mode are published.
class Outline {
    friend struct OutlineTest;
#ifdef _WIN32
    using Socket=SOCKET;
    static constexpr Socket invalid=INVALID_SOCKET;
    static void drop(Socket s){if(s!=invalid)closesocket(s);}
#else
    using Socket=int;
    static constexpr Socket invalid=-1;
    static void drop(Socket s){if(s!=invalid)close(s);}
#endif
    std::mutex mutex;
    std::condition_variable changed;
    std::string requested,geometry;
    bool exiting=false;
    unsigned revision=0;
    std::thread thread;
    static bool adb(const std::string& id,std::initializer_list<std::string> args){
#ifdef _WIN32
        std::string command="adb.exe -t "+id;
        for(auto& s:args)command+=" "+s;
        STARTUPINFOA si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if(!CreateProcessA(nullptr,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return false;
        DWORD exitCode=1;
        if(WaitForSingleObject(pi.hProcess,6000)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&exitCode);
        else TerminateProcess(pi.hProcess,1);
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
        return exitCode==0;
#else
        std::vector<const char*> argv{"adb","-t",id.c_str()};
        for(auto& s:args)argv.push_back(s.c_str());
        argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        for(int i=0;i<3;i++)posix_spawn_file_actions_addopen(&actions,i,"/dev/null",O_RDWR,0);
        pid_t pid;
        int fail=posix_spawnp(&pid,"adb",&actions,nullptr,const_cast<char**>(argv.data()),environ);
        posix_spawn_file_actions_destroy(&actions);
        if(fail)return false;
        int status;
        while(waitpid(pid,&status,0)<0)if(errno!=EINTR)return false;
        return WIFEXITED(status)&&WEXITSTATUS(status)==0;
#endif
    }
    static Socket local(){
#ifdef _WIN32
        return WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,nullptr,0,WSA_FLAG_NO_HANDLE_INHERIT|WSA_FLAG_OVERLAPPED);
#else
        return socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);
#endif
    }
    static bool writeAll(Socket s,const std::string& msg){
        size_t off=0;
        while(off<msg.size()){
#ifdef _WIN32
            int n=send(s,msg.data()+off,int(msg.size()-off),0);
#else
            auto n=send(s,msg.data()+off,msg.size()-off,MSG_NOSIGNAL);
#endif
            if(n<=0)return false;
            off+=n;
        }
        return true;
    }
    struct Server {
        Socket listener=invalid,events=invalid;
        sockaddr_in addr{};
        std::string route,data;
        std::mutex guard;
        std::thread reader;
        std::atomic<bool> stopping{false};
        std::string message(){return "data: "+data+"\n\n";}
        void publish(const std::string& next){
            std::lock_guard lock(guard);
            if(data==next)return;
            data=next;
            if(events!=invalid&&!writeAll(events,message())){drop(events);events=invalid;}
        }
        void handle(Socket s){
#ifdef _WIN32
            DWORD timeout=700;
#else
            timeval timeout{0,700000};
#endif
            setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(const char*)&timeout,sizeof timeout);
            setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,(const char*)&timeout,sizeof timeout);
            std::string req;
            char buf[2048];
            for(int i=0;i<5&&req.find("\r\n\r\n")==std::string::npos&&!stopping;i++){
                // A browser can open a speculative connection and never send
                // a request. Bound its wait independently of socket options.
                fd_set pending;
                FD_ZERO(&pending);
                FD_SET(s,&pending);
                timeval wait{0,350000};
                if(select(int(s)+1,&pending,nullptr,nullptr,&wait)<=0)break;
                int n=recv(s,buf,sizeof buf,0);
                if(n<=0)break;
                req.append(buf,n);
            }
            const std::string headers="HTTP/1.1 200 OK\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'\r\n";
            if(req.starts_with("GET "+route+" HTTP/1.")){
                writeAll(s,headers+"Content-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: "+
                    std::to_string(sizeof(outlinePage)-1)+"\r\n\r\n"+outlinePage);
            }else if(req.starts_with("GET "+route+"updates HTTP/1.")){
                std::lock_guard lock(guard);
                if(!stopping&&writeAll(s,headers+"Content-Type: text/event-stream\r\nConnection: close\r\n\r\n"+message())){
                    drop(events);events=s;return;
                }
            }else writeAll(s,"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            drop(s);
        }
        bool open(){
            unsigned char token[16];
#ifdef _WIN32
            if(BCryptGenRandom(nullptr,token,sizeof token,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
            int len=sizeof addr;
#else
            if(getrandom(token,sizeof token,0)!=sizeof token)return false;
            socklen_t len=sizeof addr;
#endif
            route="/";
            for(auto b:token){const char* hex="0123456789abcdef";route+=hex[b>>4];route+=hex[b&15];}
            route+="/";
            addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
            listener=local();
            if(listener==invalid||bind(listener,(sockaddr*)&addr,sizeof addr)||getsockname(listener,(sockaddr*)&addr,&len)||listen(listener,8))return false;
            reader=std::thread([this]{
                while(!stopping){
                    auto s=accept(listener,nullptr,nullptr);
                    if(s==invalid)break;
                    if(stopping){drop(s);break;}
                    handle(s);
                }
            });
            return true;
        }
        void finish(){
            if(reader.joinable()){
                stopping=true;
#ifdef _WIN32
                // Wake accept before closing its handle. A close from the other
                // thread can leave a synchronous Winsock accept pending.
                Socket wake=local();
                if(wake!=invalid){
                    u_long nonblocking=1;
                    ioctlsocket(wake,FIONBIO,&nonblocking);
                    connect(wake,(sockaddr*)&addr,sizeof addr);
                }
#else
                shutdown(listener,SHUT_RDWR);
#endif
                reader.join();
#ifdef _WIN32
                drop(wake);
#endif
            }
            drop(listener);listener=invalid;
            if(events!=invalid){writeAll(events,"event: end\ndata: stop\n\n");drop(events);events=invalid;}
        }
        ~Server(){finish();}
    };
    void run(){
        unsigned seen=0;
        std::unique_lock lock(mutex);
        while(!exiting){
            changed.wait(lock,[&]{return revision!=seen||exiting;});
            if(exiting)break;
            seen=revision;
            if(requested.empty()){state=0;continue;}
            std::string id=requested,initial=geometry;
            lock.unlock();
            state=1;
            Server server;
            server.data=initial;
            bool started=server.open();
            auto port=std::to_string(ntohs(server.addr.sin_port));
            auto spec="tcp:"+port;
            bool mapped=started&&adb(id,{"reverse","--no-rebind",spec,spec});
            lock.lock();
            bool needed=!exiting&&requested==id;
            lock.unlock();
            bool opened=mapped&&needed&&adb(id,{"shell","am","start","-a","android.intent.action.VIEW","-d","http://127.0.0.1:"+port+server.route});
            state=opened?2:-1;
            lock.lock();
            while(opened&&!exiting&&requested==id){
                seen=revision;
                auto next=geometry;
                lock.unlock();
                server.publish(next);
                lock.lock();
                changed.wait(lock,[&]{return revision!=seen||exiting;});
            }
            lock.unlock();
            server.finish();
            if(mapped&&!adb(id,{"reverse","--remove",spec}))state=-2;
            else if(opened)state=0;
            lock.lock();
        }
    }
public:
    std::atomic<int> state{0};
    void set(std::string id,const Profile& q,bool ink){
        if(id.empty()||id.size()>16||id.find_first_not_of("0123456789")!=id.npos||!q.valid())return;
        std::lock_guard lock(mutex);
        if(!thread.joinable()){
#ifdef _WIN32
            WSADATA ws{};
            if(WSAStartup(MAKEWORD(2,2),&ws)){state=-1;return;}
#endif
            thread=std::thread([this]{run();});
        }
        requested=id;geometry=outlineData(q,ink);++revision;changed.notify_one();
    }
    void stop(){
        std::lock_guard lock(mutex);
        requested.clear();++revision;changed.notify_one();
    }
    ~Outline(){
        if(!thread.joinable())return;
        {std::lock_guard lock(mutex);exiting=true;changed.notify_one();}
        thread.join();
#ifdef _WIN32
        WSACleanup();
#endif
    }
};
