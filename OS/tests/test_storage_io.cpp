// Run only in a new disposable directory. No attached devices or user files.
#include "terminal_io.h"
#include "file_browser.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <sys/stat.h>
namespace fs=std::filesystem;
using namespace termfs;
static int fault=0;
extern "C" ssize_t __real_write(int,const void*,size_t);
extern "C" ssize_t __wrap_write(int fd,const void* p,size_t n){
    if(fault==1 && n>32)n=32; // fragmented write
    if(fault==2){errno=ENOSPC;return -1;}
    if(fault==3){errno=0;return 0;}
    return __real_write(fd,p,n);
}
extern "C" int __real_fsync(int);
extern "C" int __wrap_fsync(int fd){
    if(fault==4){char c=42;assert(pwrite(fd,&c,1,0)==1);} // media wrote a different byte
    if(fault==5){errno=EIO;return -1;}
    return __real_fsync(fd);
}
struct IO {
    uint64_t room=1ULL<<34;int until=-1;bool available=true,readOnly=false;
    bool acquire(int){return true;}
    bool mounted(int){return true;}
    bool valid(int i){return i!=1 || available;}
    bool writable(int i){return !(i==1 && readOnly);}
    uint64_t freeBytes(int){return room;}
    int poll(int a,int b){
        if(!until--)available=false;
        return valid(a)&&valid(b)?0:ENODEV;
    }
    void emit(const char*){}
    const char *root(int i){return alias(i)+1;}
    unsigned nonce(){return 9;}
} io;
int run(Operation op,const std::string& a,const std::string& b=""){
    Request r{};r.op=op;
    if(!resolve("/",a.c_str(),r.from)||(!b.empty()&&!resolve("/",b.c_str(),r.to)))return EINVAL;
    return execute(r,io);
}
using Clock=std::chrono::steady_clock;
static long elapsed(Clock::time_point start){return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();}
int main(int argc,char**argv){
    assert(fs::is_empty("."));
    for(auto d:{"sd","usb","internal"})assert(fs::create_directory(d));
    if(argc>1 && !strcmp(argv[1],"lfn")){
        auto start=Clock::now();
        for(unsigned i=0;i<311;i++)std::ofstream("sd/isim "+std::to_string(i)+".TXT")<<i;
        const std::string longName="Iğdır Şİşe çayı "+std::string(135,'x')+".TXT";
        std::ofstream("sd/"+longName)<<"test";
        auto t=elapsed(start);start=Clock::now();
        FileBrowser b("sd");assert(b.refresh());
        unsigned seen=0;bool found=false;
        do{
            seen+=b.count();
            for(unsigned k=0;k<b.count();k++)if(b.entry(k)->name==longName){
                char text[FileBrowser::TEXT_PAGE+1];bool more;
                assert(b.textPage(k,0,text,sizeof(text),more)&&!strcmp(text,"test")&&!more);
                found=true;
            }
        }while(b.hasNextBatch()&&b.changeBatch(true));
        assert(found&&seen==312);
        printf("PASS long Turkish mixed-case TXT filename, %u entries, small files %ld us, listing %ld us\n",seen,t,elapsed(start));
        assert(run(Make,"/usb/Deneme Şubat")==0);
        auto dst="/usb/Deneme Şubat/"+longName;
        assert(run(Copy,"/sd/"+longName,dst)==0);
        assert(run(Move,dst,"/usb/Deneme Şubat/test.txt")==0);
        assert(run(Move,"/usb/Deneme Şubat","/usb/Klasör")==0);
        assert(run(Copy,"/sd/"+longName,"/usb/Klasör/test.txt")==EEXIST);
        return 0;
    }
    std::ofstream("sd/src")<<std::string(60000,'Z');
    if(argc>1 && !strcmp(argv[1],"faults")){
        for(int i:{4,2,3,5}){
            fault=i;
            assert(run(Move,"/sd/src","/usb/out")!=0);
            assert(fs::exists("sd/src") && fs::is_empty("usb"));
        }
        fault=0;io.room=4096;
        assert(run(Move,"/sd/src","/usb/out")==ENOSPC);
        io.room=1ULL<<34;io.readOnly=true;
        assert(run(Move,"/sd/src","/usb/out")==EROFS);
        io.readOnly=false;io.until=2;
        assert(run(Move,"/sd/src","/usb/out")==ENODEV);
        assert(fs::exists("sd/src") && fs::is_empty("usb"));
        io.available=true;fault=1;
        assert(!run(Move,"/sd/src","/usb/out"));
        assert(!fs::exists("sd/src") && fs::file_size("usb/out")==60000);
        puts("PASS corruption, short/zero writes, ENOSPC, fsync, removal, read-only and partial cleanup");
        return 0;
    }
    std::vector<char> data(16384);for(unsigned i=0;i<data.size();++i)data[i]=char(i*31);
    for(unsigned mb:{1,16}){
        auto start=Clock::now();
        std::string name="/seq"+std::to_string(mb)+".bin";
        std::ofstream src("internal"+name,std::ios::binary);
        for(unsigned k=0;k<mb*64;k++)src.write(data.data(),data.size());
        src.close();assert(src.good());auto wr=elapsed(start);start=Clock::now();
        std::ifstream in("internal"+name,std::ios::binary);
        for(unsigned k=0;k<mb*64;k++)assert(in.read(data.data(),data.size()));
        in.close();auto rd=elapsed(start);start=Clock::now();
        assert(run(Copy,"/internal"+name,"/sd"+name)==0);
        assert(run(Move,"/sd"+name,"/usb"+name)==0);
        assert(!fs::exists("sd"+name));
        printf("PASS host %u MiB write=%ld us read=%ld us verified copy + move=%ld us\n",mb,wr,rd,elapsed(start));
    }
}
