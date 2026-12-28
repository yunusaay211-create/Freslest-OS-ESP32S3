#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <sys/stat.h>

// Stream uncompressed RIFF/WAVE into the existing 24 kHz mono PWM queue.
// Only the reader task owns this object, its FILE and the volume lease.
class WavePcm {
    FILE *file=nullptr;
    uint8_t bytes[4096];
    uint32_t rate=0,remaining=0,phase=0;
    unsigned width=0,stride=0,at=0,end=0;
    int16_t current=0;
    static uint16_t u16(const uint8_t *p){return unsigned(p[0])|(unsigned(p[1])<<8);}
    static uint32_t u32(const uint8_t *p){return u16(p)|(uint32_t(u16(p+2))<<16);}
    int sample(unsigned i)const{return width==2?int16_t(u16(bytes+i)):(int(bytes[i])-128)*256;}
public:
    bool open(FILE *f){
        struct stat st{};
        if(!f || fstat(fileno(f),&st) || st.st_size<44 || st.st_size>INT32_MAX)return false;
        uint8_t h[16];
        if(fread(h,1,12,f)!=12 || memcmp(h,"RIFF",4) || memcmp(h+8,"WAVE",4) ||
           u32(h+4)!=uint32_t(st.st_size-8))return false;
        uint32_t left=st.st_size-12;
        for(unsigned i=0;i<64 && left>=8;++i){
            if(fread(h,1,8,f)!=8)return false;
            uint32_t n=u32(h+4);left-=8;
            if(n>left || n+(n&1)>left)return false;
            left-=n+(n&1);
            if(!memcmp(h,"data",4)){
                if(!stride || !n || n%stride)return false;
                remaining=n;file=f;return true;
            }
            if(!memcmp(h,"fmt ",4)){
                if(n<16 || rate || fread(h,1,16,f)!=16 || u16(h)!=1)return false;
                auto channels=u16(h+2),bits=u16(h+14);
                rate=u32(h+4);width=bits/8;stride=width*channels;
                if((bits!=8 && bits!=16) || (channels!=1 && channels!=2) ||
                   rate<8000 || rate>48000 || u16(h+12)!=stride || u32(h+8)!=rate*stride)return false;
                n-=16;
            }
            if(n && fseek(f,long(n+(n&1)),SEEK_CUR))return false;
        }
        return false;
    }
    int read(int16_t *out,unsigned capacity){
        unsigned n=0;
        while(n<capacity){
            if(phase>=rate){out[n++]=current;phase-=rate;continue;}
            if(at==end){
                if(!remaining)break;
                end=remaining<sizeof(bytes)?remaining:sizeof(bytes);
                if(fread(bytes,1,end,file)!=end)return -1;
                at=0;remaining-=end;
            }
            int value=sample(at);
            if(stride>width)value=(value+sample(at+width))/2;
            current=value;at+=stride;phase+=24000;
        }
        return int(n);
    }
};
