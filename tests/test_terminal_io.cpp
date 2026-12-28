// Run in a fresh temporary directory. Only local disposable folders are mounted.
#include "terminal_io.h"
#include <cassert>
#include <string>
#include <vector>

struct Mounts {
    bool unplugged=false;
    int remaining=-1;
    std::vector<std::string> lines;
    bool acquire(int v){return v!=2 || !unplugged;}
    bool writable(int){return true;}
    uint64_t freeBytes(int){return 1ULL<<34;}
    bool mounted(int v){return acquire(v);}
    bool valid(int v){return acquire(v);}
    int poll(int,int){return remaining>=0 && remaining--==0?ECANCELED:0;}
    void emit(const char *s){lines.push_back(s);}
    const char *root(int v){return termfs::alias(v)+1;}
    unsigned nonce(){return 184;}
};
int main(){
    using namespace termfs;
    for(int i=0;i<3;++i)assert(!mkdir(alias(i)+1,0700));
    Args args;
    char quoted[]="cp \"photos and text.txt\" '/usb/hello world.txt'";
    char broken[]="rm \"oops";
    char excessive[]="cp a b c";
    assert(parse(quoted,args)&&args.count==3&&!strcmp(args.v[1],"photos and text.txt"));
    assert(!parse(broken,args)&&!parse(excessive,args));
    char path[Path];
    for(auto bad:{"/sd/../firmware","/internal//name","/usb/a\\b","/sdX","/nvs","/usb/.hidden","/internal/s. "})
        assert(!resolve("/",bad,path));
    for(auto blocked:{"/internal","/internal/fIrMwArE/file","/sd/games/d","/usb/apps","/internal/note.txt"})
        assert(!writable(blocked));
    Mounts io;
    Request req{};
    auto run=[&](Operation op,const char *src,const char *dest=nullptr){
        req={};req.op=op;
        assert(resolve("/internal",src,req.from));
        if(dest)assert(resolve("/internal",dest,req.to));
        return execute(req,io);
    };
    assert(run(List,"/")==0&&io.lines.size()==3);
    assert(run(Make,"my folder")==0&&run(Change,"my folder")==0);
    assert(run(Touch,"notes.txt")==0);
    auto *f=fopen("internal/notes.txt","w");assert(f);
    fputs("test line\n",f);assert(!fclose(f));
    assert(run(Read,"notes.txt")==0&&io.lines.back()=="test line");
    assert(run(Copy,"notes.txt","/sd/a file")==0);
    assert(run(Copy,"notes.txt","/sd/a file")==EEXIST);
    assert(run(Copy,"notes.txt","/usb/firmware/test")==EACCES);
    io.remaining=1;
    assert(run(Copy,"notes.txt","/usb/cancel")==ECANCELED);
    assert(access("usb/cancel",F_OK)&&access("usb/.fmui-copy-000000b8",F_OK));
    io.unplugged=true;
    assert(run(Move,"/sd/a file","/usb/new")==ENODEV&&!access("sd/a file",F_OK));
    io.unplugged=false;
    assert(run(Move,"/sd/a file","/usb/new")==0&&access("sd/a file",F_OK));
    assert(run(Delete,"/usb/new")==0&&!access("usb/new",F_OK));
    f=fopen("usb/new","a");assert(f);fputs("changed",f);assert(!fclose(f));
    req.approved=true;assert(execute(req,io)==EBUSY);
    assert(run(Delete,"/usb/new")==0&&!req.approved);req.approved=true;
    assert(execute(req,io)==0&&access("usb/new",F_OK));
    assert(run(Delete,"/internal")==EACCES);
}
