#include "fpm2.h"
#include <stdlib.h>
#include <errno.h>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif
namespace fpm2 {
// Each local native module must be approved by the system build. VM files
// retain their independent bytecode validation and never use native dispatch.
struct Approved { uint32_t length; uint8_t digest[32]; };
static constexpr Approved trusted[]={
#include "fpm2_catalog.inc"
};
static bool listed(size_t n){
    for(auto &p:trusted)if(p.length==n)return true;
    return false;
}
bool valid(const uint8_t *b,size_t n){
    if(!b || n<288 || !listed(n) || memcmp(b,"FPM2\3\11\1\3\1\4\0\1",12) ||
       fpm::word(b+208)!=n || fpm::word(b+236)!=1)return false;
    for(auto &p:trusted)if(p.length==n && !memcmp(b+n-32,p.digest,32))
        return fpm::matchesHash(b,n-32,p.digest);
    return false;
}
bool readLocal(fpm::Program &p,const char *path,uint8_t **retain){
    if(retain){free(*retain);*retain=nullptr;}
    p.size=0;
    FILE *f=fopen(path,"rb");if(!f)return false;
    size_t first=fread(p.data,1,256,f);
    if(first!=256 || memcmp(p.data,"FPM2",4)){
        size_t len=first+fread(p.data+first,1,fpm::Limit-first,f);
        bool ok=fgetc(f)==EOF && !ferror(f);
        fclose(f);
        p.size=len;
        if(ok && p.valid())return true;
        p.size=0;return false;
    }
    uint32_t len=fpm::word(p.data+208);
    if(!listed(len) || len<288){fclose(f);return false;}
#ifdef ESP_PLATFORM
    auto *b=(uint8_t*)heap_caps_malloc(len,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    auto *b=(uint8_t*)malloc(len);
#endif
    if(!b){fclose(f);errno=ENOMEM;return false;}
    memcpy(b,p.data,256);
    bool ok=fread(b+256,1,len-256,f)==len-256 && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    ok=ok&&valid(b,len);
    if(ok)p.size=len;
    if(ok && retain)*retain=b;else free(b);
    return ok;
}
}
