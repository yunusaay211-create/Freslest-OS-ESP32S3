#pragma once
#include "tjpgd.h"
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstring>
namespace movie {
struct Header {
 char magic[4];
 uint16_t w,h,fps,reserved;
 uint32_t rate,frames;
 unsigned samples()const{return 24000/fps;}
 unsigned limit()const{return w<=256?32768:w<=320?49152:98304;}
 bool fits(uint64_t bytes)const{
  if(!valid() || bytes<sizeof(Header))return false;
  const uint64_t overhead=4+2*samples();
  const uint64_t payload=bytes-sizeof(Header);
  return payload>=frames*(overhead+4) && payload<=frames*(overhead+limit());
 }
 bool valid()const{
  return !memcmp(magic,"FSV1",4)&&!reserved&&w>=64&&h>=64&&w<=480&&h<=320&&!(w%16||h%16)&&
    fps>=6&&fps<=60&&rate==24000&&!(rate%fps)&&frames&&frames<=UINT32_MAX/samples();
 }
};
static_assert(sizeof(Header)==20);
struct Picture {uint16_t *pixels;unsigned pts;};
struct Packet {
 uint8_t *jpeg;
 int16_t *pcm;
 uint32_t size;
 bool read(FILE *file,const Header &h){
  return fread(&size,4,1,file)==1 && size>=4 && size<=h.limit() &&
    fread(jpeg,1,size,file)==size && jpeg[0]==255&&jpeg[1]==216&&
    jpeg[size-2]==255&&jpeg[size-1]==217 && fread(pcm,2,h.samples(),file)==h.samples();
 }
};
struct Layout {
 int w,h,x,y;
 bool vga,half;
 void setup(Header in,bool useVga,int lw,int lh){
  vga=useVga;
  half=!vga&&(in.w>lw||in.h>lh);
  int a=in.w>>half,b=in.h>>half;
  int u=std::max((a+3)/4,(b+2)/3);
  w=vga?4*u:a;h=vga?3*u:b;x=(w-a)/2;y=(h-b)/2;
 }
 bool decode(const Header &in,const Packet &pkt,Picture &frame,void *work)const{
  struct IO{const uint8_t *ptr;size_t remaining;uint16_t *dst;int stride,w,h;};
  IO io{pkt.jpeg,pkt.size,frame.pixels+y*w+x,w,in.w>>half,in.h>>half};
  JDEC jd{};jd.swap=!vga;
  auto take=[](JDEC *jd,uint8_t *dst,size_t n)->size_t{
   auto &s=*static_cast<IO*>(jd->device);
   n=std::min(n,s.remaining);
   if(dst)memcpy(dst,s.ptr,n);
   s.ptr+=n;s.remaining-=n;return n;
  };
  auto copy=[](JDEC *jd,void *data,JRECT *r)->int{
   auto &s=*static_cast<IO*>(jd->device);
   if(r->left>r->right||r->top>r->bottom||r->right>=s.w||r->bottom>=s.h)return 0;
   int n=r->right-r->left+1;
   auto *src=static_cast<const uint16_t*>(data);
   for(int k=r->top;k<=r->bottom;k++){
    memcpy(s.dst+k*s.stride+r->left,src,n*2);
    src+=n;
   }
   return 1;
  };
  return jd_prepare(&jd,take,work,TJPGD_WORKSPACE_SIZE,&io)==JDR_OK&&
     jd.width==in.w&&jd.height==in.h&&jd_decomp(&jd,copy,half)==JDR_OK;
 }
};
}
