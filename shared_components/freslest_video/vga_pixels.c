// SPDX-License-Identifier: MIT
// RGB565/indexed source -> physical RGB332, same bit order as V1.0 VGA core.
#include "vga_pixels.h"
#include "vga_tuning.h"
#include "freslest_cursor.h"
#include <stddef.h>
#include <string.h>
#ifdef FRESLEST_FMUI_VGA
// Flat panels and glyph edges have the same stable bus code in both paint paths.
static uint8_t red[32], green[64], blue[32];
static bool colors_ready;
static uint8_t indexed_mask;
void vga_os_tune(uint32_t tune,bool single_rg,bool single_blue){
 unsigned mode=tune&15,r=vga_part(tune,1),g=vga_part(tune,2),b=vga_part(tune,3);
 // Auto uses the original single-pin threshold at unity, even when a
 // different channel is being adjusted. Do not switch the whole table to RGB111.
 for(unsigned i=0;i<32;i++){
  red[i]=!mode&&single_rg?(i*r>=100?0x80:0):vga_channel(i,31,r,mode,0,4)<<5;
  blue[i]=!mode&&single_blue?(i*b>=100?2:0):vga_channel(i,31,b,mode,1,4);
 }
 for(unsigned i=0;i<64;i++)
  green[i]=!mode&&single_rg?(i*g>=200?0x10:0):vga_channel(i,63,g,mode,0,4)<<2;
 // Untouched full-depth indexed channels keep their native RGB888 bit slices.
 indexed_mask=(mode||single_rg||r!=10?0xe0:0) |
              (mode||single_rg||g!=10?0x1c:0) |
              (mode||single_blue||b!=10?0x03:0);
 colors_ready=true;
}
void vga_os_color_depth(bool single_rg,bool single_blue){
 vga_os_tune(VGA_DEFAULT,single_rg,single_blue);
}
static uint8_t from565(uint16_t c){return red[c>>11]|green[(c>>5)&63]|blue[c&31];}
static uint8_t from_wire565(uint16_t c){return from565(__builtin_bswap16(c));}
#else
static uint8_t from565(uint16_t c){return ((c>>8)&0xe0)|((c>>6)&0x1c)|((c>>3)&3);}
static uint8_t from_wire565(uint16_t c){return (c&0xe0)|((c&7)<<2)|((c>>11)&3);}
#endif

static uint16_t columns[VGA_WIDTH];
#ifdef FRESLEST_FMUI_VGA
// Desktop reduction only. Pixel centres are in Q5, and every fit from 80
// through 95 percent samples two valid neighbours on each axis. The same
// calculation is used for an entire frame and for each dirty rectangle.
static inline unsigned centre(int x,int source,int output){
 return ((2*x+1)*source*16+output/2)/output-16;
}
static inline uint16_t blend565(uint16_t a,uint16_t b,unsigned weight){
 if(a==b)return a;
 // Guard bits split B, R and G into independent 10, 10 and 11 bit lanes.
 const uint32_t mask=0x07e0f81fu;
 uint32_t lo=(a|((uint32_t)a<<16))&mask,hi=(b|((uint32_t)b<<16))&mask;
 uint32_t q=((lo*(32-weight)+hi*weight+0x02008010u)>>5)&mask;
 return (uint16_t)(q|(q>>16));
}
// Use identical direct addressing for complete and damaged native frames.
// Keep the existing color tables and wire byte order in both paths.
static void native_desktop(uint8_t *dest,const uint16_t *src,int count,bool swap){
 if(swap){for(int i=0;i<count;i++)dest[i]=from_wire565(src[i]);}
 else{for(int i=0;i<count;i++)dest[i]=from565(src[i]);}
}
static int cached_width;
static void reduce_desktop(uint8_t *dest,const uint16_t *src,vga_viewport_t v,
                           int x0,int y0,int x1,int y1,bool swap){
 if(cached_width!=v.w){
  for(int x=0;x<v.w;x++)columns[x]=centre(x,VGA_WIDTH,v.w);
  cached_width=v.w;
 }
 for(int y=y0;y<y1;y++){
  unsigned fy=centre(y,VGA_HEIGHT,v.h);
  const uint16_t *top=src+(fy>>5)*VGA_WIDTH,*bottom=top+VGA_WIDTH;
  uint8_t *row=dest+(v.y+y)*VGA_WIDTH+v.x;
  for(int x=x0;x<x1;x++){
   unsigned fx=columns[x],i=fx>>5;
   uint16_t a=top[i],b=top[i+1],c=bottom[i],d=bottom[i+1];
   // Flat panels keep exactly their original bus code. No temporal or
   // spatial dithering is introduced on backgrounds or at glyph edges.
   if(a==b && c==d && a==c){row[x]=swap?from_wire565(a):from565(a);continue;}
   if(swap){
    a=__builtin_bswap16(a);b=__builtin_bswap16(b);
    c=__builtin_bswap16(c);d=__builtin_bswap16(d);
   }
   row[x]=from565(blend565(blend565(a,b,fx&31),blend565(c,d,fx&31),fy&31));
  }
 }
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
 static uint8_t colors[256];
#ifdef FRESLEST_FMUI_VGA
 if(!colors_ready)vga_os_color_depth(false,false);
#endif
 if(pal)for(unsigned i=0;i<256;i++){
  uint32_t rgb=pal[i];
#ifdef FRESLEST_FMUI_VGA
  uint8_t packed=vga_pack_rgb332(rgb,rgb>>8,rgb>>16);
  uint8_t adjusted=red[(rgb&255)>>3]|green[(rgb>>10)&63]|blue[(rgb>>19)&31];
  colors[i]=(packed&~indexed_mask)|(adjusted&indexed_mask);
#else
  colors[i]=vga_pack_rgb332(rgb,rgb>>8,rgb>>16);
#endif
 }
 vga_viewport_t view=vga_viewport(percent);
 // Clear only safe-area borders; the active rectangle is fully overwritten.
 memset(dest,0,(size_t)view.y*VGA_WIDTH);
 memset(dest+(size_t)(view.y+view.h)*VGA_WIDTH,0,(size_t)view.y*VGA_WIDTH);
#ifdef FRESLEST_FMUI_VGA
 if(!pal && w==VGA_WIDTH && h==VGA_HEIGHT && view.w==VGA_WIDTH){
  native_desktop(dest,source,VGA_WIDTH*VGA_HEIGHT,swap);
  if(cursor)draw_cursor(dest,view,w,h,cx,cy);
  return true;
 }
 if(!pal && w==VGA_WIDTH && h==VGA_HEIGHT && view.w<VGA_WIDTH){
  for(int y=0;y<view.h;y++){
   uint8_t *row=dest+(view.y+y)*VGA_WIDTH;
   memset(row,0,view.x);memset(row+view.x+view.w,0,view.x);
  }
  reduce_desktop(dest,source,view,0,0,view.w,view.h,swap);
  if(cursor)draw_cursor(dest,view,w,h,cx,cy);
  return true;
 }
 cached_width=0;
#endif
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
#ifdef FRESLEST_FMUI_VGA
 if(!colors_ready)vga_os_color_depth(false,false);
#endif
 vga_viewport_t v=vga_viewport(percent);
 for(unsigned i=0;i<dirty->count;++i){
  fl_rect_t r=dirty->rect[i];
  int left=r.left<0?0:r.left, right=r.right>w?w:r.right;
  int top=r.top<0?0:r.top, bottom=r.bottom>h?h:r.bottom;
  if(left>=right||top>=bottom)continue;
#ifdef FRESLEST_FMUI_VGA
  if(w==VGA_WIDTH && h==VGA_HEIGHT && v.w==VGA_WIDTH){
   for(int y=top;y<bottom;y++){
    int pos=y*VGA_WIDTH+left;
    native_desktop(dest+pos,src+pos,right-left,true);
   }
   continue;
  }
  if(w==VGA_WIDTH && h==VGA_HEIGHT && v.w<VGA_WIDTH){
   // Include pixels whose second tap, rather than their first, changed.
   int x0=left?(left-1)*v.w/w:0,y0=top?(top-1)*v.h/h:0;
   int x1=right<w?((right+1)*v.w+w-1)/w:v.w;
   int y1=bottom<h?((bottom+1)*v.h+h-1)/h:v.h;
   reduce_desktop(dest,src,v,x0,y0,x1,y1,true);
   continue;
  }
#endif
  const int x0=(left*v.w+w-1)/w,x1=(right*v.w+w-1)/w;
  const int y0=(top*v.h+h-1)/h,y1=(bottom*v.h+h-1)/h;
  for(int y=y0;y<y1;++y){
   const uint16_t *in=src+(y*h/v.h)*w;
   uint8_t *out=dest+(y+v.y)*VGA_WIDTH+v.x;
   // Increment the rational source coordinate without dividing in the pixel loop.
   int numerator=x0*w, sx=numerator/v.w, rem=numerator%v.w;
   for(int x=x0;x<x1;++x){
    out[x]=from_wire565(in[sx]);
    rem+=w;
    while(rem>=v.w){rem-=v.w;++sx;}
   }
  }
 }
 if(cursor)draw_cursor(dest,v,w,h,cx,cy);
}
