// Build with the same tjpgd.c and tjpgdcnf.h as the OS, without hardware.
#include "movie_frame.h"
#include <cassert>
#include <vector>
#include <string>
using namespace movie;
int main(int argc,char **argv){
 assert(argc>1);
 unsigned count=0;
 for(int a=1;a<argc;a++){
  auto *f=fopen(argv[a],"rb");assert(f);
  Header h;assert(fread(&h,sizeof h,1,f)==1&&h.valid());
  std::vector<unsigned char> raw(h.limit()),work(TJPGD_WORKSPACE_SIZE);
  std::vector<int16_t> pcm(h.samples());
  Packet pkt{raw.data(),pcm.data(),0};
  Layout d[3];
  d[0].setup(h,false,480,320);d[1].setup(h,false,320,240);d[2].setup(h,true,0,0);
  assert(d[0].w==h.w&&d[0].h==h.h&&d[1].w<=320&&d[1].h<=240);
  assert(d[2].w<=480&&d[2].h<=360&&d[2].w*3==d[2].h*4);
  std::vector<uint16_t> p[3];
  for(int i=0;i<3;++i)p[i].resize(d[i].w*d[i].h);
  bool active=false;
  for(unsigned n=0;n<h.frames;++n){
   assert(pkt.read(f,h));
   for(auto sample:pcm)active|=sample!=0;
   for(int i=0;i<3;++i){
    Picture pic{p[i].data(),0};
    assert(d[i].decode(h,pkt,pic,work.data()));
    ++count;
   }
   for(int y=0;y<h.h;++y)for(int x=0;x<h.w;++x){
    auto pix=p[0][x+y*h.w];
    assert(pix==__builtin_bswap16(p[2][(y+d[2].y)*d[2].w+x+d[2].x]));
    if(!d[1].half)assert(pix==p[1][x+y*h.w]);
   }
  }
  assert(fgetc(f)==EOF);fclose(f);
  std::string path=argv[a];
  if(path.find("rotasyon.fsv")!=std::string::npos)assert(h.h>h.w&&!active);
  printf("%s  %ux%u  %u frames  %u fps  audio %d\n",argv[a],h.w,h.h,h.frames,h.fps,active);
  h.w=0;assert(!h.valid());
 }
 printf("PASS  %u decodes\n",count);
}
