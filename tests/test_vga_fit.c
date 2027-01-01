// SPDX-License-Identifier: MIT
// Host oracle for the production converters. No frame-sized test memory is
// linked into firmware. In particular, don't compare a cursor against itself.
#include "vga_pixels.h"
#include "vga_tuning.h"
#include "doom_rgb332.h"
#include "freslest_cursor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { N=VGA_WIDTH*VGA_HEIGHT };
static uint16_t source[N], doom[N];
static uint8_t out[N], patch[N], indices[320*240], rgb[768];
static uint32_t palette[256];

static int inside(vga_viewport_t v,int x,int y){
 return x>=v.x && y>=v.y && x<v.x+v.w && y<v.y+v.h;
}
static void check_indexed(unsigned fit){
 vga_viewport_t v=vga_viewport(fit);
 assert(v.w==640*(int)fit/100 && v.h==480*(int)fit/100 && v.w*3==v.h*4);
 assert(v.x*2+v.w==640 && v.y*2+v.h==480);
 memset(out,0xa5,sizeof out);
 memset(doom,0xa5,sizeof doom);
 assert(vga_convert_fit(out,indices,320,240,palette,false,false,0,0,fit));
 assert(doom_rgb332_frame(doom,indices,false,0,0,fit));
 assert(vga_convert_doom(patch,indices,false,0,0,fit));
 for(int y=0;y<480;++y)for(int x=0;x<640;++x){
  int i=y*640+x;
  unsigned expected=0;
  if(inside(v,x,y)){
   int sx=(2*(x-v.x)+1)*320/(2*v.w);
   int sy=(2*(y-v.y)+1)*240/(2*v.h);
   expected=indices[320*sy+sx];
  }
  assert(out[i]==expected && doom[i]==expected && patch[i]==expected);
 }
}

static void check_colors(unsigned fit){
 // Check both sides of the first green threshold, including genuine G0.
 static const uint16_t color[]={0,0xffff,0xf800,0x07e0,0x001f,0xffe0,0x07ff,0xf81f,0x00a0,0x8410,0x0100};
 static const uint8_t bus[]={0,255,0xe0,0x1c,3,0xfc,0x1f,0xe3,0,0x92,4};
 vga_viewport_t v=vga_viewport(fit);
 for(int i=0;i<N;++i)source[i]=color[(i%640)/60];
 assert(vga_convert_fit(out,source,640,480,NULL,false,false,0,0,fit));
 for(int i=0;i<N;++i)source[i]=__builtin_bswap16(source[i]);
 assert(vga_convert_fit(patch,source,640,480,NULL,true,false,0,0,fit));
 assert(!memcmp(out,patch,N));
 for(int y=0;y<480;++y)for(int x=0;x<640;++x){
  int pos=y*640+x;
  if(!inside(v,x,y))assert(!out[pos]);
  else {
   int a=(x-v.x)*640/v.w, b=((x-v.x+1)*640-1)/v.w;
   if(a/60==b/60)assert(out[pos]==bus[a/60]);
  }
 }
}
static void check_ramp(unsigned fit){
 vga_viewport_t v=vga_viewport(fit);
 for(int i=0;i<N;++i){
  unsigned gray=(i%640)*255/639;
  source[i]=((gray>>3)<<11)|((gray>>2)<<5)|(gray>>3);
 }
 assert(vga_convert_fit(out,source,640,480,NULL,false,false,0,0,fit));
 const uint8_t *first=out+640*v.y+v.x;
 assert(first[0]==0 && first[v.w-1]==255);
 for(int x=1;x<v.w;++x){
  assert((first[x]>>5)>=(first[x-1]>>5));
  assert((first[x]&28)>=(first[x-1]&28));
  assert((first[x]&3)>=(first[x-1]&3));
 }
 for(int y=1;y<v.h;++y)assert(!memcmp(first,first+y*640,v.w));
}
static void check_hotspot(unsigned fit){
 vga_viewport_t v=vga_viewport(fit);
 memset(source,255,sizeof source);
 assert(vga_convert_fit(patch,source,640,480,NULL,true,false,0,0,fit));
 int ox=0,oy=0;
 for(int n=0;n<100;++n){
  int x=n<4?(n&1)*639:(n*139)%640;
  int y=n<4?(n/2)*479:(n*83)%480;
  fl_damage_t d={0};
  fl_damage_add(&d,ox,oy,FRESLEST_CURSOR_W,FRESLEST_CURSOR_H);
  fl_damage_add(&d,x,y,FRESLEST_CURSOR_W,FRESLEST_CURSOR_H);
  vga_convert_regions(patch,source,640,480,&d,true,x,y,fit);
  int px=v.x+((2*x+1)*v.w)/1280,py=v.y+((2*y+1)*v.h)/960;
  assert(patch[640*py+px]==0);
  assert(vga_convert_fit(out,source,640,480,NULL,true,true,x,y,fit));
  assert(!memcmp(patch,out,N));
  ox=x;oy=y;
 }
 // Partially visible cursors may never paint into the black surround.
 for(int j=-18;j<0;++j){
  assert(vga_convert_fit(out,source,640,480,NULL,true,true,-1,j,fit));
  for(int y=0;y<480;++y)for(int x=0;x<640;++x)
   if(!inside(v,x,y))assert(!out[640*y+x]);
 }
}
static void check_client(unsigned fit){
 vga_viewport_t v=vga_viewport(fit);
 for(int i=0;i<480*320;++i)source[i]=(i%480+i/480)&1?0xffff:0;
 assert(vga_convert_fit(patch,source,480,320,NULL,true,false,0,0,fit));
 for(int y=0;y<v.h;++y)for(int x=0;x<v.w;++x){
  int sx=fit==100?x*480/v.w:(2*x+1)*480/(2*v.w);
  int sy=fit==100?y*320/v.h:(2*y+1)*320/(2*v.h);
  assert(patch[(y+v.y)*640+v.x+x]==(((sx+sy)&1)?255:0));
 }
 for(int k=0;k<16;++k){
  int x=k?157*k%480:479,y=k?61*k%320:319;
  source[480*y+x]^=65535;
  fl_damage_t d={0};
  fl_damage_add(&d,x,y,1,1);
  vga_convert_regions(patch,source,480,320,&d,false,0,0,fit);
  assert(vga_convert_fit(out,source,480,320,NULL,true,false,0,0,fit));
  assert(!memcmp(patch,out,N));
 }
}
// A reference box integrator in twentieths, independent of the Q5 packed
// implementation. Allow one DAC step for rounding between 565 filter passes.
static void check_checkerboard(unsigned fit){
 vga_viewport_t v=vga_viewport(fit);
 int pitch=fit/5;
 for(int i=0;i<N;++i)source[i]=((i%640+i/640)&1)?65535:0;
 assert(vga_convert_fit(out,source,640,480,NULL,true,false,0,0,fit));
 for(int y=0;y<v.h;++y)for(int x=0;x<v.w;++x){
  int sum=0;
  for(int sy=y*20;sy<(y+1)*20;){
   int y1=(sy/pitch+1)*pitch;
   if(y1>(y+1)*20)y1=(y+1)*20;
   for(int sx=x*20;sx<(x+1)*20;){
    int x1=(sx/pitch+1)*pitch;
    if(x1>(x+1)*20)x1=(x+1)*20;
    if((sx/pitch+sy/pitch)&1)sum+=(y1-sy)*(x1-sx);
    sx=x1;
   }
   sy=y1;
  }
  unsigned c=out[(v.y+y)*640+v.x+x];
  int expected=(sum*7+200)/400;
  int r=c>>5,g=(c>>2)&7,b=c&3,blue=(sum*3+200)/400;
  assert(r>=expected-1 && r<=expected+1 && g>=expected-1 && g<=expected+1);
  assert(b>=blue-1 && b<=blue+1);
 }
}

int main(void){
 for(int i=0;i<256;++i){
  rgb[3*i]=i&224;rgb[3*i+1]=(i&28)<<3;rgb[3*i+2]=(i&3)<<6;
  palette[i]=rgb[3*i]|(rgb[3*i+1]<<8)|(rgb[3*i+2]<<16);
 }
 for(int i=0;i<320*240;++i)indices[i]=(i%320+59*(i/320))&255;
 vga_doom_palette(rgb);doom_rgb332_palette(rgb);
 for(unsigned fit=80;fit<=100;fit+=5){
  for(unsigned slot=0;slot<4;++slot){
   unsigned tune=VGA_DEFAULT|(slot<<16);
   vga_os_tune(tune,false,false);doom_rgb332_tune(tune,false,false);
   check_indexed(fit);
   check_colors(fit);
   printf("PASS %u%% %u Hz, 256 colours, RGB565 endian, Doom words, borders\n",fit,vga_clock(tune));
  }
  check_ramp(fit);
  check_hotspot(fit);
  check_client(fit);
  check_checkerboard(fit);
  printf("PASS %u%% greyscale, hotspots, dirty regions, client, checkerboard\n",fit);
 }
}
