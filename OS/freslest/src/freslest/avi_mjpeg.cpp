#include "avi_mjpeg.h"
#include <algorithm>
#include <cstring>
#include <climits>

namespace mjpeg {
namespace {
uint32_t le(const uint8_t *p){
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
bool tag(const uint8_t *p,const char *id){return !memcmp(p,id,4);}
bool take(FILE *f,void *p,size_t n){return fread(p,1,n,f)==n;}
struct Chunk {
    uint8_t id[8];
    uint32_t bytes,next;
    bool header(FILE *file,uint32_t at,uint32_t stop){
        if(at>stop || stop-at<8 || !take(file,id,8))return false;
        bytes=le(id+4);
        uint32_t left=stop-at-8;
        if(bytes>left || (bytes&1)>left-bytes)return false;
        next=at+8+bytes+(bytes&1);
        return true;
    }
};
size_t readJpeg(JDEC *jd,uint8_t *buf,size_t n){
    auto &out=*static_cast<Image*>(jd->device);
    n=std::min(n,out.left);
    if(buf)memcpy(buf,out.source,n);
    out.source+=n;out.left-=n;
    return n;
}
int block(JDEC *jd,void *pixels,JRECT *r){
    auto &out=*static_cast<Image*>(jd->device);
    if(r->right>=out.sw||r->bottom>=out.sh||r->left>r->right||r->top>r->bottom)return 0;
    auto src=static_cast<uint16_t*>(pixels);
    for(unsigned row=r->top;row<=r->bottom;++row){
        for(unsigned j=out.y[row];j<out.y[row+1];++j){
            auto dst=out.pixels+j*out.w;
            for(unsigned col=r->left;col<=r->right;++col)
                for(unsigned i=out.x[col];i<out.x[col+1];++i)dst[i]=src[col-r->left];
        }
        src+=r->right-r->left+1;
    }
    return 1;
}
}
bool Reader::open(FILE *source){
    *this={};file=source;
    uint8_t b[56];
    if(!file || fseek(file,0,SEEK_END))return false;
    long len=ftell(file);
    if(len<12 || len>INT32_MAX || fseek(file,0,SEEK_SET) || !take(file,b,12) ||
       !tag(b,"RIFF") || !tag(b+8,"AVI ") || le(b+4)!=uint32_t(len-8))return false;
    // At most RIFF -> hdrl -> strl. Skip padding and optional index/metadata.
    uint32_t boundary[3]={uint32_t(len)},resume[3]={},at=12,depth=0;
    bool avih=false,strh=false;
    for(unsigned budget=0;budget<128;++budget){
        if(depth&&at==boundary[depth]){at=resume[depth--];continue;}
        Chunk c;
        if(fseek(file,at,SEEK_SET) || !c.header(file,at,boundary[depth]))return false;
        if(tag(c.id,"LIST")){
            if(c.bytes<4 || !take(file,b,4))return false;
            if((!depth&&tag(b,"hdrl"))||(depth==1&&tag(b,"strl"))){
                ++depth;boundary[depth]=at+8+c.bytes;resume[depth]=c.next;at+=12;
                continue;
            }
            if(!depth && tag(b,"movi")){
                start=pos=at+12;end=at+8+c.bytes;
                return avih&&strh&&frames&&(end-start)/12>=frames;
            }
        }else if(depth==1&&tag(c.id,"avih")){
            if(avih || c.bytes<56 || !take(file,b,56) || le(b+24)!=1)return false;
            frames=le(b+16);width=le(b+32);height=le(b+36);
            if(!width||!height||width>640||height>640||width*height>640*480||frames>1000000)return false;
            avih=true;
        }else if(depth==2&&tag(c.id,"strh")){
            if(!avih||strh||c.bytes<56||!take(file,b,56)||!tag(b,"vids")||
               !(tag(b+4,"MJPG")||tag(b+4,"mjpg"))||le(b+32)!=frames)return false;
            scale=le(b+20);rate=le(b+24);
            if(!scale||scale>1000000||rate<scale||rate>60*scale)return false;
            strh=true;
        }
        at=c.next;
    }
    return false;
}
bool Reader::next(uint8_t *buffer,uint32_t &bytes){
    bytes=0;
    if(index>=frames)return false;
    for(unsigned budget=0;budget<32;++budget){
        Chunk c;
        if(!c.header(file,pos,end))return false;
        pos=c.next;
        if(tag(c.id,"JUNK")){if(fseek(file,pos,SEEK_SET))return false;continue;}
        if(!(tag(c.id,"00dc")||tag(c.id,"00db"))||c.bytes<4||c.bytes>MaxFrame)return false;
        bytes=c.bytes;
        if(buffer){
            if(!take(file,buffer,bytes)||((bytes&1)&&fgetc(file)==EOF))return false;
        }else if(fseek(file,pos,SEEK_SET))return false;
        ++index;return true;
    }
    return false;
}
void Image::fit(unsigned width,unsigned height,unsigned availW,unsigned availH){
    sw=width;sh=height;
    if(sw*availH>=sh*availW){w=availW;h=std::max(1u,sh*w/sw);}
    else {h=availH;w=std::max(1u,sw*h/sh);}
    for(unsigned i=0;i<=sw;++i)x[i]=(i*w+sw-1)/sw;
    for(unsigned i=0;i<=sh;++i)y[i]=(i*h+sh-1)/sh;
}
bool Image::decode(const uint8_t *jpeg,size_t size){
    if(!pixels||!jpeg||size<4||size>MaxFrame||jpeg[0]!=255||jpeg[1]!=216||
       jpeg[size-2]!=255||jpeg[size-1]!=217)return false;
    source=jpeg;left=size;decoder.swap=0;
    return jd_prepare(&decoder,readJpeg,pool,sizeof(pool),this)==JDR_OK &&
           decoder.width==sw && decoder.height==sh && jd_decomp(&decoder,block,0)==JDR_OK;
}
}
