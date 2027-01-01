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
// Store the first source index, a third-tap flag and the leading Q5
// coverage in the existing 16-bit column table. Each output interval
// covers 20/16, 20/17, 20/18 or 20/19 source pixels. Only 20/17 can
// straddle three pixels, and only when the first one contributes 1 or 2
// twentieths. The interval ends exactly at the last source edge.
enum { WEIGHT_MASK=31, THIRD_TAP=32, INDEX_SHIFT=6 };
static inline unsigned coverage(unsigned x,unsigned source,unsigned output){
 unsigned pos=x*source, first=output-pos%output;
 unsigned lead=(first*32+source/2)/source;
 return ((pos/output)<<INDEX_SHIFT)|(first+output<source?THIRD_TAP:0)|lead;
}
static inline uint16_t blend565(uint16_t a,uint16_t b,unsigned weight){
 if(a==b)return a;
 // Guard bits split B, R and G into independent 10, 10 and 11 bit lanes.
 const uint32_t mask=0x07e0f81fu;
 uint32_t lo=(a|((uint32_t)a<<16))&mask,hi=(b|((uint32_t)b<<16))&mask;
 uint32_t q=((lo*(32-weight)+hi*weight+0x02008010u)>>5)&mask;
 return (uint16_t)(q|(q>>16));
}
// At 85% the middle pixel covers 17/20, or 27/32. Keep all three
// coefficients summing to 32, so a solid colour is always unchanged.
static inline uint16_t blend3(uint16_t a,uint16_t b,uint16_t c,unsigned lead){
 const uint32_t mask=0x07e0f81fu;
 uint32_t lo=(a|((uint32_t)a<<16))&mask,mid=(b|((uint32_t)b<<16))&mask;
 uint32_t hi=(c|((uint32_t)c<<16))&mask;
 uint32_t q=((lo*lead+mid*27+hi*(5-lead)+0x02008010u)>>5)&mask;
 return (uint16_t)(q|(q>>16));
}
static inline uint16_t filtered_row(const uint16_t *p,unsigned fx,bool swap){
 uint16_t a=p[0],b=p[1];
 if(swap){a=__builtin_bswap16(a);b=__builtin_bswap16(b);}
 if(!(fx&THIRD_TAP))return blend565(b,a,fx&WEIGHT_MASK);
 return blend3(a,b,swap?__builtin_bswap16(p[2]):p[2],fx&WEIGHT_MASK);
}
// A boundary between two solid bands should not acquire a third colour.
// Require two matching rows on each side across the entire horizontal
// footprint. One-pixel rules, gradients and checkerboards retain area coverage.
static inline bool same_span(const uint16_t *p,uint16_t color,bool wide){
 return p[0]==color && p[1]==color && (!wide || p[2]==color);
}
static inline bool band_edge(const uint16_t *p,unsigned y,bool wide){
 if(!y || y+2>=VGA_HEIGHT)return false;
 return same_span(p-VGA_WIDTH,p[0],wide) &&
        same_span(p+2*VGA_WIDTH,p[VGA_WIDTH],wide);
}
static inline bool edge_85(const uint16_t *p,unsigned y,bool wide){
 return p[0]!=p[VGA_WIDTH] && same_span(p,p[0],wide) &&
        same_span(p+VGA_WIDTH,p[VGA_WIDTH],wide) && band_edge(p,y,wide);
}
static uint16_t filter_85(const uint16_t *p,unsigned fx,unsigned fy,bool swap){
 unsigned y=fy>>INDEX_SHIFT;
 bool wide=fx&THIRD_TAP;
 if(edge_85(p,y,wide) ||
    ((fy&THIRD_TAP) && edge_85(p+VGA_WIDTH,y+1,wide))){
  // The middle tap covers 17/20 in a three-row interval. Ties in a
  // two-row interval belong to the row containing the pixel centre.
  uint16_t c=(fy&WEIGHT_MASK)>16?p[0]:p[VGA_WIDTH];
  return swap?__builtin_bswap16(c):c;
 }
 uint16_t a=filtered_row(p,fx,swap),b=filtered_row(p+VGA_WIDTH,fx,swap);
 if(!(fy&THIRD_TAP))return blend565(b,a,fy&WEIGHT_MASK);
 return blend3(a,b,filtered_row(p+2*VGA_WIDTH,fx,swap),fy&WEIGHT_MASK);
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
  for(int x=0;x<v.w;x++)columns[x]=coverage(x,VGA_WIDTH,v.w);
  cached_width=v.w;
 }
 for(int y=y0;y<y1;y++){
  unsigned fy=coverage(y,VGA_HEIGHT,v.h);
  const uint16_t *top=src+(fy>>INDEX_SHIFT)*VGA_WIDTH,*bottom=top+VGA_WIDTH;
  uint8_t *row=dest+(v.y+y)*VGA_WIDTH+v.x;
  // Only 85% can span three input samples. Choose the kernel once per
  // row so 80%, 90% and 95% never test for a third tap inside the loop.
  if(v.w==VGA_WIDTH*85/100){
   for(int x=x0;x<x1;x++){
    unsigned fx=columns[x];
    row[x]=from565(filter_85(top+(fx>>INDEX_SHIFT),fx,fy,swap));
   }
   continue;
  }
  for(int x=x0;x<x1;x++){
   unsigned fx=columns[x],i=fx>>INDEX_SHIFT;
   uint16_t a=top[i],b=top[i+1],c=bottom[i],d=bottom[i+1];
   // Flat panels keep exactly their original bus code. No temporal or
   // spatial dithering is introduced on backgrounds or at glyph edges.
   if(a==b && c==d && (a==c || band_edge(top+i,fy>>INDEX_SHIFT,false))){
    uint16_t pixel=(fy&WEIGHT_MASK)>16?a:c;
    row[x]=swap?from_wire565(pixel):from565(pixel);
    continue;
   }
   if(swap){
    a=__builtin_bswap16(a);b=__builtin_bswap16(b);
    c=__builtin_bswap16(c);d=__builtin_bswap16(d);
   }
   row[x]=from565(blend565(blend565(d,c,fx&WEIGHT_MASK),blend565(b,a,fx&WEIGHT_MASK),fy&WEIGHT_MASK));
  }
 }
}
#endif
vga_viewport_t vga_viewport(unsigned percent){
 if(percent<80||percent>100||percent%5)percent=90;
 int w=VGA_WIDTH*percent/100,h=VGA_HEIGHT*percent/100;
 return (vga_viewport_t){(VGA_WIDTH-w)/2,(VGA_HEIGHT-h)/2,w,h};
}
// Anchor a reduced cursor at the projected centre of its logical hotspot.
// Round the sprite edges relative to that anchor so a one-pixel tip cannot
// disappear as it moves. Clip partially visible sprites to the active area.
static int cursor_edge(vga_axis_t axis,int origin,int offset){
 if(axis.dst>=axis.src)return vga_edge(axis,origin+offset);
 int anchor=((axis.src+origin)*axis.dst+axis.dst/2)/axis.src-axis.dst;
 int edge=anchor+vga_edge(axis,offset);
 return edge<0?0:edge>axis.dst?axis.dst:edge;
}
static void draw_cursor(uint8_t *dest, vga_viewport_t view, int w, int h, int cx, int cy){
 if(cx>=w||cy>=h||cx<=-FRESLEST_CURSOR_W||cy<=-FRESLEST_CURSOR_H)return;
 vga_axis_t ax=vga_axis(w,view.w,view.w==VGA_WIDTH);
 vga_axis_t ay=vga_axis(h,view.h,view.h==VGA_HEIGHT);
 int x0=cx<0?-cx:0,x1=w-cx<FRESLEST_CURSOR_W?w-cx:FRESLEST_CURSOR_W;
 uint16_t edges[FRESLEST_CURSOR_W+1];
 for(int x=x0;x<=x1;++x)edges[x]=cursor_edge(ax,cx,x);
 for(int y=0;y<FRESLEST_CURSOR_H&&cy+y<h;y++){
  if(cy+y<0)continue;
  int top=cursor_edge(ay,cy,y),bottom=cursor_edge(ay,cy,y+1);
  for(int x=x0;x<x1;x++){
   unsigned p=freslest_cursor_pixel(x,y);
   if(!p)continue;
   int left=edges[x],right=edges[x+1];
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
  colors[i]=red[(rgb&255)>>3]|green[(rgb>>10)&63]|blue[(rgb>>19)&31];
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
 vga_axis_t ax=vga_axis(w,view.w,view.w==VGA_WIDTH);
 vga_axis_t ay=vga_axis(h,view.h,view.h==VGA_HEIGHT);
 for(int x=0;x<view.w;x++)columns[x]=vga_sample(ax,x);
 for(int y=0;y<view.h;y++){
  int sy=vga_sample(ay,y);uint8_t *row=dest+(size_t)(y+view.y)*VGA_WIDTH;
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
 if(!dest||!src||!dirty||!vga_source_size(w,h))return;
 if(dirty->full || dirty->count>FL_DAMAGE_LIMIT){
  vga_convert_fit(dest,src,w,h,NULL,true,cursor,cx,cy,percent);
  return;
 }
 vga_viewport_t v=vga_viewport(percent);
 vga_axis_t ax=vga_axis(w,v.w,v.w==VGA_WIDTH),ay=vga_axis(h,v.h,v.h==VGA_HEIGHT);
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
   // The band classifier also reads one row outside the sampled interval.
   if(top>0)--top;
   if(bottom<h)++bottom;
   int x0=left*v.w/w,y0=top*v.h/h;
   int x1=(right*v.w+w-1)/w,y1=(bottom*v.h+h-1)/h;
   reduce_desktop(dest,src,v,x0,y0,x1,y1,true);
   continue;
  }
#endif
  const int x0=vga_edge(ax,left),x1=vga_edge(ax,right);
  const int y0=vga_edge(ay,top),y1=vga_edge(ay,bottom);
  for(int y=y0;y<y1;++y){
   const uint16_t *in=src+vga_sample(ay,y)*w;
   uint8_t *out=dest+(y+v.y)*VGA_WIDTH+v.x;
   // Increment the rational source coordinate without dividing in the pixel loop.
   int numerator=x0*w+ax.bias, sx=numerator/v.w, rem=numerator%v.w;
   for(int x=x0;x<x1;++x){
    out[x]=from_wire565(in[sx]);
    rem+=w;
    while(rem>=v.w){rem-=v.w;++sx;}
   }
  }
 }
 if(cursor)draw_cursor(dest,v,w,h,cx,cy);
}
