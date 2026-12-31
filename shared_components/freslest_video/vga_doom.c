// SPDX-License-Identifier: MIT
// Doom-only indexed protocol: original PLAYPAL RGB888 -> cached RGB332.
// No LCD byte swapping, RGB565 round trip, or temporal color alternation.
#include "vga_pixels.h"
#include "freslest_cursor.h"
#include <string.h>
static uint8_t colors[256];
static bool palette_ready;
void vga_doom_palette(const uint8_t *rgb){
 if(!rgb)return;
 for(unsigned i=0;i<256;i++)colors[i]=vga_pack_rgb332(rgb[i*3],rgb[i*3+1],rgb[i*3+2]);
 palette_ready=true;
}
bool vga_convert_doom(uint8_t *dest,const uint8_t *src,bool cursor,int cx,int cy,unsigned percent){
 if(!dest||!src||!palette_ready)return false;
 vga_viewport_t view=vga_viewport(percent);
 vga_axis_t ax=vga_axis(320,view.w,view.w==VGA_WIDTH);
 vga_axis_t ay=vga_axis(240,view.h,view.h==VGA_HEIGHT);
 static uint16_t columns[VGA_WIDTH];
 for(int x=0;x<view.w;x++)columns[x]=vga_sample(ax,x);
 memset(dest,0,(size_t)view.y*VGA_WIDTH);
 memset(dest+(size_t)(view.y+view.h)*VGA_WIDTH,0,(size_t)view.y*VGA_WIDTH);
 for(int y=0;y<view.h;y++){
  int sy=vga_sample(ay,y);uint8_t *row=dest+(size_t)(view.y+y)*VGA_WIDTH;
  memset(row,0,view.x);memset(row+view.x+view.w,0,view.x);
  uint8_t *out=row+view.x;
  for(int x=0;x<view.w;x++){
   int sx=columns[x];
   uint8_t c=colors[src[sy*320+sx]];
   if(cursor&&sx>=cx&&sy>=cy&&sx<cx+FRESLEST_CURSOR_W&&sy<cy+FRESLEST_CURSOR_H){
    unsigned p=freslest_cursor_pixel(sx-cx,sy-cy);if(p)c=p==1?0:p==2?255:0x17;
   }
   out[x]=c;
  }
 }
 return true;
}
