// SPDX-License-Identifier: MIT
// RGB565/indexed source -> physical RGB332, same bit order as V1.0 VGA core.
#include "vga_pixels.h"
#include "freslest_cursor.h"
#include <stddef.h>
#include <string.h>
static uint8_t from565(uint16_t c){return ((c>>8)&0xe0)|((c>>6)&0x1c)|((c>>3)&3);}
static uint8_t from_wire565(uint16_t c){return (c&0xe0)|((c&7)<<2)|((c>>11)&3);}
#ifdef FRESLEST_FMUI_VGA
// Keep the ordered color quantization on physical VGA coordinates in both update paths.
static inline uint8_t desktop_rgb332(uint16_t wire,int x,int y){
    static const uint8_t threshold[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    static const uint8_t red[32]={0,4,7,11,14,18,22,25,29,33,36,40,43,47,51,54,58,61,65,69,72,76,79,83,87,90,94,98,101,105,108,112};
    static const uint8_t green[64]={0,2,4,5,7,9,11,12,14,16,18,20,21,23,25,27,28,30,32,34,36,37,39,41,43,44,46,48,50,52,53,55,57,59,60,62,64,66,68,69,71,73,75,76,78,80,82,84,85,87,89,91,92,94,96,98,100,101,103,105,107,108,110,112};
    static const uint8_t blue[32]={0,2,3,5,6,8,9,11,12,14,15,17,19,20,22,23,25,26,28,29,31,33,34,36,37,39,40,42,43,45,46,48};
    unsigned t=threshold[y&3][x&3], color=__builtin_bswap16(wire);
    return ((red[color>>11]+t)>>4)<<5 | ((green[(color>>5)&63]+t)>>4)<<2 | ((blue[color&31]+t)>>4);
}
#endif
vga_viewport_t vga_viewport(unsigned percent){
 if(percent<80||percent>100||percent%5)percent=90;
 int w=VGA_WIDTH*percent/100,h=VGA_HEIGHT*percent/100;
 return (vga_viewport_t){(VGA_WIDTH-w)/2,(VGA_HEIGHT-h)/2,w,h};
}
static void draw_cursor(uint8_t *dest, vga_viewport_t view, int w, int h, int cx, int cy){
 if(cx>=w||cy>=h||cx<=-FRESLEST_CURSOR_W||cy<=-FRESLEST_CURSOR_H)return;
 for(int y=0;y<FRESLEST_CURSOR_H&&cy+y<h;y++){
  if(cy+y<0)continue;
  int top=((cy+y)*view.h+h-1)/h, bottom=((cy+y+1)*view.h+h-1)/h;
  for(int x=0;x<FRESLEST_CURSOR_W&&cx+x<w;x++){
   if(cx+x<0)continue;
   unsigned p=freslest_cursor_pixel(x,y);
   if(!p)continue;
   int left=((cx+x)*view.w+w-1)/w, right=((cx+x+1)*view.w+w-1)/w;
   uint8_t color=p==1?0:p==2?255:from565(0x057f);
   for(int row=top;row<bottom;row++)
    memset(dest+(row+view.y)*VGA_WIDTH+view.x+left,color,right-left);
  }
 }
}
bool vga_convert_fit(uint8_t *dest,const void *source,int w,int h,const uint32_t *pal,bool swap,bool cursor,int cx,int cy,unsigned percent){
 if(!dest||!source||!vga_source_size(w,h))return false;
 // OS/Doom each have one video producer. Keep the coordinate scratch out of
 // the small OS main-task stack; no DMA consumer reads this lookup table.
 static uint16_t columns[VGA_WIDTH];
 static uint8_t colors[256];
 if(pal)for(unsigned i=0;i<256;i++){
  uint32_t rgb=pal[i];colors[i]=vga_pack_rgb332(rgb,rgb>>8,rgb>>16);
 }
 vga_viewport_t view=vga_viewport(percent);
 // Clear only safe-area borders; the active rectangle is fully overwritten.
 memset(dest,0,(size_t)view.y*VGA_WIDTH);
 memset(dest+(size_t)(view.y+view.h)*VGA_WIDTH,0,(size_t)view.y*VGA_WIDTH);
 if(w==view.w){for(int x=0;x<view.w;x++)columns[x]=x;}
 else{for(int x=0;x<view.w;x++)columns[x]=x*w/view.w;}
 for(int y=0;y<view.h;y++){
  int sy=y*h/view.h;uint8_t *row=dest+(size_t)(y+view.y)*VGA_WIDTH;
  memset(row,0,view.x);memset(row+view.x+view.w,0,view.x);
  uint8_t *out=row+view.x;
  if(pal){
   const uint8_t *in=(const uint8_t*)source+(size_t)sy*w;
   for(int x=0;x<view.w;x++)out[x]=colors[in[columns[x]]];
  }else{
   const uint16_t *in=(const uint16_t*)source+(size_t)sy*w;
#ifdef FRESLEST_FMUI_VGA
   if(swap && w==VGA_WIDTH && h==VGA_HEIGHT){
    for(int x=0;x<view.w;x++)out[x]=desktop_rgb332(in[columns[x]],x+view.x,y+view.y);
   }else
#endif
   if(swap){for(int x=0;x<view.w;x++)out[x]=from_wire565(in[columns[x]]);}
   else{for(int x=0;x<view.w;x++)out[x]=from565(in[columns[x]]);}
  }
 }
 if(cursor)draw_cursor(dest,view,w,h,cx,cy);
 return true;
}

bool vga_convert(uint8_t *dest,const void *src,int w,int h,const uint32_t *pal,bool swap,bool cursor,int x,int y){
 return vga_convert_fit(dest,src,w,h,pal,swap,cursor,x,y,100);
}

// Both OS sprites contain wire-order RGB565. Preserve the exact full-frame fit mapping.
void vga_convert_regions(uint8_t *dest,const uint16_t *src,int w,int h,const fl_damage_t *dirty,
                         bool cursor,int cx,int cy,unsigned percent){
 vga_viewport_t v=vga_viewport(percent);
 for(unsigned i=0;i<dirty->count;++i){
  fl_rect_t r=dirty->rect[i];
  int left=r.left<0?0:r.left, right=r.right>w?w:r.right;
  int top=r.top<0?0:r.top, bottom=r.bottom>h?h:r.bottom;
  if(left>=right||top>=bottom)continue;
  const int x0=(left*v.w+w-1)/w,x1=(right*v.w+w-1)/w;
  const int y0=(top*v.h+h-1)/h,y1=(bottom*v.h+h-1)/h;
  for(int y=y0;y<y1;++y){
   const uint16_t *in=src+(y*h/v.h)*w;
   uint8_t *out=dest+(y+v.y)*VGA_WIDTH+v.x;
   // Increment the rational source coordinate without dividing in the pixel loop.
   int numerator=x0*w, sx=numerator/v.w, rem=numerator%v.w;
   for(int x=x0;x<x1;++x){
#ifdef FRESLEST_FMUI_VGA
    if(w==VGA_WIDTH && h==VGA_HEIGHT)out[x]=desktop_rgb332(in[sx],x+v.x,y+v.y);
    else
#endif
    out[x]=from_wire565(in[sx]);
    rem+=w;
    while(rem>=v.w){rem-=v.w;++sx;}
   }
  }
 }
 if(cursor)draw_cursor(dest,v,w,h,cx,cy);
}
