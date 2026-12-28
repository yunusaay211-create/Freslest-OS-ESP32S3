#include "../freslest/src/freslest/storage_stats.cpp"
#include <cassert>
#include <initializer_list>
#include <thread>
#include <cstdio>
namespace storage {
const char *path(int i){return i==0?"/littlefs":i==1?"/sd":"/usb";}
}
extern "C" int __real__open_r(_reent*,const char*,int f,int){return f;}
extern "C" int __real__close_r(_reent*,int fd){return fd<0?-1:0;}
extern "C" ssize_t __real__read_r(_reent*,int,void*,size_t n){return n;}
extern "C" ssize_t __real__write_r(_reent*,int,const void*,size_t n){return n?int(n)-1:-1;}
int main(){
    using namespace storage;
    for(auto invalid:{"/usb2/a","/dev/uart","/sdx","/sd","/"}){
        int fd=__wrap__open_r(nullptr,invalid,5,0);
        __wrap__read_r(nullptr,fd,nullptr,1024);__wrap__close_r(nullptr,fd);
        for(unsigned v=0;v<3;v++)assert(!counters(v).open && !counters(v).read);
    }
    assert(__wrap__open_r(nullptr,"/sd/bad",-1,0)==-1 && !counters(1).open);
    auto count=[](const char *p,int d){
        int fd=__wrap__open_r(nullptr,p,d,0);
        for(int i=0;i<10000;i++){
            assert(__wrap__read_r(nullptr,fd,nullptr,123)==123);
            assert(__wrap__write_r(nullptr,fd,nullptr,6)==5);
            assert(__wrap__write_r(nullptr,fd,nullptr,0)==-1);
        }
        __wrap__close_r(nullptr,fd);
    };
    std::thread a(count,"/sd/a",3),b(count,"/usb/b",4),c(count,"/littlefs/c",5);
    a.join();b.join();c.join();
    for(unsigned v=0;v<3;v++){
        auto stat=counters(v);
        assert(!stat.open && stat.read==1230000 && stat.written==50000);
    }
    puts("PASS counters: concurrent descriptors, reuse, exact path boundary, short writes and failed opens");
}
