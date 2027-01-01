// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
// Mode, red, green, blue and clock preset are stored as one validated NVS value.
#define VGA_DEFAULT 0x0AAA0u
// Native 640x480 desktop and integer 2x Doom on a fresh VGA installation.
// LCD startup profiles retain their existing safe area. Saved sizes win.
#define VGA_INITIAL_FIT(preset) ((preset) == 25175 ? 100u : 90u)
static inline unsigned vga_part(uint32_t v,unsigned i){return (v>>(4*i))&15u;}
static inline int vga_tune_valid(uint32_t v){
 if(v>=0x40000u || (v&15)>3)return 0;
 for(unsigned i=1;i<=3;i++)if(vga_part(v,i)>15 || vga_part(v,i)<5)return 0;
 return 1;
}
static inline unsigned vga_clock(uint32_t v){
 const unsigned hz[]={25175000,24000000,25000000,26000000};
 return hz[vga_part(v,4)&3];
}
static inline unsigned vga_level(unsigned input,unsigned max,unsigned gain,unsigned levels,unsigned phase){
 unsigned d=max*10, scaled=input*gain*levels;
 if(scaled>=levels*d)return levels;
 return (scaled+d*phase/8)/d;
}
// RGB221 replicates full scale on D7/D4/D1 too. It is a color mapping,
// never a change to the Installer pin map. Phase 4 selects nearest rounding.
static inline unsigned vga_channel(unsigned value,unsigned max,unsigned gain,
                                   unsigned mode,unsigned blue,unsigned phase){
 if(mode==3)return vga_level(value,max,gain,1,phase)*(blue?3:7);
 if(mode==2){
  if(blue)return vga_level(value,max,gain,1,phase)*3;
  unsigned level=vga_level(value,max,gain,3,phase);
  // Expand 00,01,10,11 to 000,010,101,111 in the three-bit DAC.
  return (level<<1)|(level>>1);
 }
 // Full-depth RGB332 is a bit projection. At unity, the result must be
 // identical for a palette byte, a 565 sample and either byte order.
 // Scale and saturate each channel independently before discarding bits.
 unsigned adjusted=(value*gain+5)/10;
 if(adjusted>max)adjusted=max;
 return adjusted*(blue?4u:8u)/(max+1);
}
static inline uint8_t vga_palette_color(uint32_t tune,unsigned mode,const uint8_t *rgb,unsigned phase){
 // Use the same input precision as the OS lookup tables for adjusted
 // RGB332. Reduced-pin modes keep their original eight-bit phase input.
 if(mode<2)
  return (uint8_t)((vga_channel(rgb[0]>>3,31,vga_part(tune,1),mode,0,4)<<5)|
                   (vga_channel(rgb[1]>>2,63,vga_part(tune,2),mode,0,4)<<2)|
                    vga_channel(rgb[2]>>3,31,vga_part(tune,3),mode,1,4));
 return (uint8_t)((vga_channel(rgb[0],255,vga_part(tune,1),mode,0,phase)<<5)|
                  (vga_channel(rgb[1],255,vga_part(tune,2),mode,0,phase)<<2)|
                   vga_channel(rgb[2],255,vga_part(tune,3),mode,1,phase));
}
