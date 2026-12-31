// SPDX-License-Identifier: MIT
// Doom owns the palette cache and the RGB332-to-DMA-word transfer contract.
#include "doom_rgb332.h"
#include "vga_pixels.h"
#include "vga_tuning.h"
#include "freslest_cursor.h"
#include <string.h>
// Only the low byte drives RGB. Widen on the existing 16-bit DMA store.
static uint8_t palette_codes[4][256];
static uint32_t tune=VGA_DEFAULT;
static unsigned mode=1;
static bool one_blue;
static uint8_t last_rgb[768];
static bool palette_ready;
void doom_rgb332_tune(uint32_t value,bool single_rg,bool single_blue){
 // Validate the complete setting, then keep only mode and RGB gains.
 // Bits 16..17 select PCLK and must never change palette quantization.
 tune=vga_tune_valid(value)?(value & 0xffffu):VGA_DEFAULT;
 mode=tune&15;
 if(!mode)mode=single_rg?3:1;
 one_blue=single_blue && !(tune&15);
 if(palette_ready)doom_rgb332_palette(last_rgb);
}
static uint16_t columns[VGA_WIDTH];
void doom_rgb332_palette(const uint8_t *rgb){
 if(!rgb)return;
 if(rgb!=last_rgb)memcpy(last_rgb,rgb,768);
 const unsigned phases[4]={1,5,7,3};
 for(unsigned j=0;j<4;j++)for(unsigned i=0;i<256;++i){
  const uint8_t *c=rgb+i*3;
  uint8_t b=tune==VGA_DEFAULT && !one_blue && mode==1?vga_pack_rgb332(c[0],c[1],c[2]):
            vga_palette_color(tune,mode,c,phases[j]);
  if(one_blue)b=(b&0xfc)|(vga_level(c[2],255,vga_part(tune,3),1,phases[j])*3);
  palette_codes[j][i]=b;
 }
 palette_ready=true;
}
bool doom_rgb332_frame(uint16_t *dest,const uint8_t *src,bool cursor,int cx,int cy,unsigned fit){
 if(!dest||!src||!palette_ready)return false;
 vga_viewport_t view=vga_viewport(fit);
 vga_axis_t ax=vga_axis(320,view.w,view.w==VGA_WIDTH);
 vga_axis_t ay=vga_axis(240,view.h,view.h==VGA_HEIGHT);
 static int mapped_width;
 if(mapped_width!=view.w){
  for(int x=0;x<view.w;++x)columns[x]=vga_sample(ax,x);
  mapped_width=view.w;
 }
 memset(dest,0,(size_t)view.y*VGA_WIDTH*sizeof(*dest));
 memset(dest+(size_t)(view.y+view.h)*VGA_WIDTH,0,(size_t)view.y*VGA_WIDTH*sizeof(*dest));
 for(int y=0;y<view.h;++y){
  int sy=vga_sample(ay,y);uint16_t *row=dest+(size_t)(view.y+y)*VGA_WIDTH;
  memset(row,0,(size_t)view.x*sizeof(*row));
  memset(row+view.x+view.w,0,(size_t)view.x*sizeof(*row));
  uint16_t *out=row+view.x;
  const uint8_t *indices=src+sy*320;
  const uint8_t *a=palette_codes[(y&1)*2],*b=palette_codes[(y&1)*2+1];
  if(view.w==640){
   // Integer 2x uses one index per pair. Keep each phase for reduced DACs.
   for(int sx=0;sx<320;sx++){
    uint8_t index=indices[sx];
    out[2*sx]=a[index];out[2*sx+1]=b[index];
   }
  }else for(int x=0;x<view.w;x+=2){
   out[x]=a[indices[columns[x]]];
   out[x+1]=b[indices[columns[x+1]]];
  }
  if(cursor && sy>=cy && sy<cy+FRESLEST_CURSOR_H && cx<320 && cx> -FRESLEST_CURSOR_W){
   int left=cx<0?0:cx, right=cx+FRESLEST_CURSOR_W>320?320:cx+FRESLEST_CURSOR_W;
   int end=vga_edge(ax,right);
   for(int x=vga_edge(ax,left);x<end;++x){
    unsigned pixel=freslest_cursor_pixel(columns[x]-cx,sy-cy);
    if(pixel)out[x]=pixel==1?0:pixel==2?255:0x17;
   }
  }
 }
 return true;
}
void doom_rgb332_expand(uint16_t *words,size_t count){
 // Progress views first produce packed RGB332 in the first half of the same
 // buffer. Expand backward so writing a word never destroys unread bytes.
 uint8_t *bytes=(uint8_t*)words;
 while(count--){words[count]=bytes[count];}
}
