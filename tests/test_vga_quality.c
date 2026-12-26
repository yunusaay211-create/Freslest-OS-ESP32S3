// SPDX-License-Identifier: MIT
// Host regression checks using the actual OS pixel converter.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vga_pixels.h"
#include "vga_tuning.h"

static uint16_t src[640*480];
static uint8_t frame[640*480], patch[640*480];
static void full(unsigned fit) {
 assert(vga_convert_fit(frame,src,640,480,NULL,true,false,0,0,fit));
}
static unsigned missing(unsigned fit,int axis) {
 const vga_viewport_t v=vga_viewport(fit);
 // Isolated one-pixel white rules. Sweep every phase, including all four edges.
 unsigned dropped=0;
 for(int offset=0;offset<32;offset++){
  memset(src,0,sizeof src);
  for(int i=offset;i<(axis?480:640);i+=32){
   if(axis)memset(src+i*640,255,640*2);
   else for(int y=0;y<480;y++)src[y*640+i]=0xffff;
  }
  full(fit);
  for(int i=offset;i<(axis?480:640);i+=32){
   int pos=i*fit/100;
   int found=0;
   for(int j=pos-1;j<=pos+1;j++){
    if(j<0||j>=(axis?v.h:v.w))continue;
    int x=axis?0:j,y=axis?j:0;
    if(frame[(v.y+y)*640+v.x+x])found=1;
   }
   if(!found)dropped++;
  }
 }
 return dropped;
}
static void partial(unsigned fit) {
 memset(src,0,sizeof src);
 full(fit);
 memcpy(patch,frame,sizeof frame);
 for(int n=0;n<48;n++){
  unsigned x=n==0?639:(n*101)%640,y=n==0?479:(n*37)%480;
  unsigned width=x+7>640?640-x:7,height=y+4>480?480-y:4;
  for(unsigned j=y;j<y+height;j++)for(unsigned i=x;i<x+width;i++)
   src[j*640+i]=(uint16_t)(0xda93u*i+0x635bu*j+0x9e79u*n);
  fl_damage_t d={0};fl_damage_add(&d,x,y,width,height);
  vga_convert_regions(patch,src,640,480,&d,false,0,0,fit);
  full(fit);assert(!memcmp(patch,frame,sizeof frame));
 }
}
int main(void) {
 vga_os_tune(VGA_DEFAULT,false,false);
 unsigned lost=0;
 for(unsigned fit=80;fit<=100;fit+=5){
  unsigned cols=missing(fit,0),rows=missing(fit,1);
  printf("fit %u%%: %u/640 columns and %u/480 rows lost\n",fit,cols,rows);lost+=cols+rows;
  partial(fit);
 }
 // An Auto red gain must leave the green and blue outputs alone, even on RGB111.
 unsigned leaks=0;
 for(int layout=0;layout<3;layout++){
  bool one_rg=layout==1,one_b=layout!=0;
  for(int i=0;i<65536;i++)src[i]=__builtin_bswap16((uint16_t)i);
  vga_os_tune(VGA_DEFAULT,one_rg,one_b);full(100);memcpy(patch,frame,sizeof frame);
  for(unsigned j=1;j<=3;j++){
   unsigned mask=j==1?0xe0:j==2?0x1c:3;
   vga_os_tune(VGA_DEFAULT+(1u<<(j*4)),one_rg,one_b);full(100);
   for(int i=0;i<65536;i++)leaks+=!!((frame[i]^patch[i])&~mask);
  }
 }
 printf("unrelated channel changes: %u; missing strokes: %u\n",leaks,lost);
 fflush(stdout);
 assert(!leaks && !lost);
 // RGB221 must span the DAC range at evenly spaced levels.
 const unsigned codes[]={0,2,5,7};
 for(int c=0;c<=3;c++)assert(vga_channel(c*85,255,10,2,0,4)==codes[c]);
 puts("PASS: VGA downscale, edge damage, Auto gain isolation and RGB221");
}
