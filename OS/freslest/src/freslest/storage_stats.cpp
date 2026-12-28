#include "storage_stats.h"
#include <cstring>
#include <sys/types.h>
#ifdef ESP_PLATFORM
#include <esp_vfs.h>
#include "storage_io.h"
#else
#include <mutex>
#define MAX_FDS 64
#define portMUX_TYPE std::mutex
#define portMUX_INITIALIZER_UNLOCKED {}
#define portENTER_CRITICAL(m) (m)->lock()
#define portEXIT_CRITICAL(m) (m)->unlock()
namespace storage { const char *path(int); }
#endif

namespace storage {
namespace {
portMUX_TYPE gate=portMUX_INITIALIZER_UNLOCKED;
uint8_t owner[MAX_FDS]{};
Counters stats[3]{};
unsigned volume(int fd){
    return unsigned(fd)<MAX_FDS?__atomic_load_n(&owner[fd],__ATOMIC_RELAXED):0;
}
void account(int fd,ssize_t bytes,bool write){
    auto v=volume(fd);
    if(!v || bytes<=0)return;
    portENTER_CRITICAL(&gate);
    (write?stats[v-1].written:stats[v-1].read)+=bytes;
    portEXIT_CRITICAL(&gate);
}
}
Counters counters(unsigned v){
    portENTER_CRITICAL(&gate);
    auto value=v<3?stats[v]:Counters{};
    portEXIT_CRITICAL(&gate);
    return value;
}
}
// IDF 5.4.4 vfs.c aliases. Forward every operation unchanged, including
// failures. Never log, allocate, wait for a volume, or hold a lock across I/O.
extern "C" {
struct _reent;
int __real__open_r(_reent*,const char*,int,int);
int __real__close_r(_reent*,int);
ssize_t __real__read_r(_reent*,int,void*,size_t);
ssize_t __real__write_r(_reent*,int,const void*,size_t);
int __wrap__open_r(_reent *r,const char *name,int flags,int mode){
    int fd=__real__open_r(r,name,flags,mode);
    if(unsigned(fd)<MAX_FDS){
        for(int i=0;i<3;i++){
            const char *root=storage::path(i);
            size_t n=strlen(root);
            if(!strncmp(name,root,n)&&name[n]=='/'){
                portENTER_CRITICAL(&storage::gate);
                __atomic_store_n(&storage::owner[fd],i+1,__ATOMIC_RELAXED);
                ++storage::stats[i].open;
                portEXIT_CRITICAL(&storage::gate);
                break;
            }
        }
    }
    return fd;
}
int __wrap__close_r(_reent *r,int fd){
    // Retire before calling close, which permits immediate descriptor reuse.
    if(storage::volume(fd)){
        portENTER_CRITICAL(&storage::gate);
        auto v=__atomic_exchange_n(&storage::owner[fd],0,__ATOMIC_RELAXED);
        if(v)--storage::stats[v-1].open;
        portEXIT_CRITICAL(&storage::gate);
    }
    return __real__close_r(r,fd);
}
ssize_t __wrap__read_r(_reent *r,int fd,void *buf,size_t n){
    ssize_t done=__real__read_r(r,fd,buf,n);
    storage::account(fd,done,false);
    return done;
}
ssize_t __wrap__write_r(_reent *r,int fd,const void *buf,size_t n){
    ssize_t done=__real__write_r(r,fd,buf,n);
    storage::account(fd,done,true);
    return done;
}
}
