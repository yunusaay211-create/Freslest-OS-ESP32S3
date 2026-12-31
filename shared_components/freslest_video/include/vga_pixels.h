// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include "freslest_damage.h"
#include <stdint.h>
enum { VGA_WIDTH=640, VGA_HEIGHT=480 };
static inline bool vga_source_size(int width, int height){
 return (width>0&&height>0&&width<=480&&height<=360)||(width==VGA_WIDTH&&height==VGA_HEIGHT);
}
#ifdef FRESLEST_FMUI_VGA
void vga_os_tune(uint32_t tune,bool single_rg,bool single_blue);
void vga_os_color_depth(bool single_rg, bool single_blue);
#endif
bool vga_convert(uint8_t *dest,const void *src,int width,int height,
                 const uint32_t *palette,bool swapped,bool cursor,int x,int y);

typedef struct {int x,y,w,h;} vga_viewport_t;
vga_viewport_t vga_viewport(unsigned percent);

// Fractional fits sample pixel centres. Keep 100% addressing intact,
// including the non-integer expansion of a 480x320 application.
typedef struct {int src,dst,bias;} vga_axis_t;
static inline vga_axis_t vga_axis(int src,int dst,bool native){
 vga_axis_t axis={src,dst,native?0:src/2};
 return axis;
}
static inline int vga_sample(vga_axis_t a,int pixel){
 return (pixel*a.src+a.bias)/a.dst;
}
// First output pixel sampling at or beyond a source boundary. Pairs
// of these bounds form half-open spans for damage, cursors and windows.
static inline int vga_edge(vga_axis_t a,int boundary){
 return (boundary*a.dst+a.src-1-a.bias)/a.src;
}

bool vga_convert_fit(uint8_t *dest,const void *src,int width,int height,const uint32_t *palette,bool swapped,bool cursor,int x,int y,unsigned percent);
void vga_doom_palette(const uint8_t *rgb888);
bool vga_convert_doom(uint8_t *dest,const uint8_t *indices,bool cursor,int x,int y,unsigned percent);

// Identical channel packing to the supplied working V1.0 core.
static inline uint8_t vga_pack_rgb332(uint8_t r,uint8_t g,uint8_t b){
 return (uint8_t)((r&0xe0)|((g&0xe0)>>3)|(b>>6));
}

void vga_convert_regions(uint8_t *dest,const uint16_t *src,int w,int h,const fl_damage_t *dirty,
                         bool cursor,int cx,int cy,unsigned percent);
