// SPDX-License-Identifier: MIT
#pragma once
#include "esp_lcd_panel_rgb.h"
#include "vga_pixels.h"
#include "vga_tuning.h"
#include "vga_wiring.h"

// LCD_CAM clocks one RGB332 code per pixel. Doom widens only the storage
// unit, leaving D8..D15 disconnected. The physical raster never follows fit.
enum { VGA_BURST=64, VGA_ROWS=24, VGA_SMALL_ROWS=20 };
_Static_assert(VGA_WIDTH%VGA_BURST==0, "DMA rows must contain whole bursts");
_Static_assert(VGA_HEIGHT%(2*VGA_ROWS)==0 && VGA_HEIGHT%(2*VGA_SMALL_ROWS)==0,
               "Both bounce buffers must end on a full frame");

static inline void vga_configure_scanout(esp_lcd_rgb_panel_config_t *c,
                                         unsigned pixel_bytes,uint32_t setting,
                                         unsigned rows){
 const int8_t *pins=&fl_board()->gpio[FP_D0];
 c->clk_src=LCD_CLK_SRC_DEFAULT;
 c->bits_per_pixel=c->data_width=8*pixel_bytes;
 c->num_fbs=2;
 c->flags.fb_in_psram=1;
 c->bounce_buffer_size_px=VGA_WIDTH*rows;
 c->dma_burst_size=VGA_BURST;
 c->hsync_gpio_num=FL_PIN(HS);
 c->vsync_gpio_num=FL_PIN(VS);
 c->pclk_gpio_num=c->de_gpio_num=c->disp_gpio_num=-1;
 for(unsigned i=0;i<sizeof(c->data_gpio_nums)/sizeof(c->data_gpio_nums[0]);i++)
  c->data_gpio_nums[i]=i<8?pins[i]:-1;
 c->timings.pclk_hz=vga_clock(setting);
 c->timings.h_res=VGA_WIDTH;
 c->timings.v_res=VGA_HEIGHT;
 c->timings.hsync_pulse_width=96;
 c->timings.hsync_back_porch=48;
 c->timings.hsync_front_porch=16;
 c->timings.vsync_pulse_width=2;
 c->timings.vsync_back_porch=33;
 c->timings.vsync_front_porch=10;
 c->timings.flags.hsync_idle_low=0;
 c->timings.flags.vsync_idle_low=0;
}

// IDF owns the internal DMA buffers and their alignment. These two PSRAM
// sources must be separate and word aligned before either is cleared.
static inline bool vga_frame_pair(const void *a,const void *b,unsigned pixel_bytes){
 uintptr_t left=(uintptr_t)a,right=(uintptr_t)b;
 return left && right && !((left|right)&3u) &&
        (left>right?left-right:right-left)>=VGA_WIDTH*VGA_HEIGHT*pixel_bytes;
}

// C4 uses literal bus codes, independent of the renderer and gain. The
// bottom grid covers all 256 codes: 8 red rows, 8 green groups, 4 blues.
static inline uint8_t vga_test_pixel(unsigned x,unsigned y){
 static const uint8_t bars[]={0xff,0xfc,0x1f,0x1c,0xe3,0xe0,0x03,0x00};
 static const uint8_t glyphs[2][5]={{0x3e,0x41,0x41,0x41,0x22},{0x18,0x14,0x12,0x7f,0x10}};
 if(x<32 || x>=608)return 0;
 x-=32;
 if(y>=32 && y<53 && x<33 && x/3!=5)
  return glyphs[x/18][(x%18)/3]&(1u<<((y-32)/3))?255:0;
 unsigned step=x/72;
 if(y>=64 && y<160)return bars[step];
 if(y>=176 && y<208)return step<<5;
 if(y>=216 && y<248)return step<<2;
 if(y>=256 && y<288)return step>>1;
 if(y>=296 && y<328)return (step<<5)|(step<<2)|(step>>1);
 if(y>=336 && y<392)return 1u<<step;
 if(y>=400 && y<464)return ((y-400)/8)*32+x/18;
 return 0;
}
