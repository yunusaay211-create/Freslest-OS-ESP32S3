// SPDX-License-Identifier: MIT
// LCD RGB565 framebuffer -> RGB332 VGA. Timing/pins from supplied V1.0 core.
#include "freslest_video.h"
#include "vga_pixels.h"
#include "vga_wiring.h"
#include "vga_tuning.h"
#include "freslest_cursor.h"
#include <string.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#ifdef ESP_PLATFORM
#include "hal/lcd_ll.h"
#include "soc/lcd_cam_struct.h"
#include "soc/gpio_struct.h"
#include "soc/gpio_sig_map.h"
#endif
#ifndef FRESLEST_VGA_PCLK_HZ
#define FRESLEST_VGA_PCLK_HZ 25175000
#endif
#ifndef FRESLEST_VGA_PRESET_ID
#define FRESLEST_VGA_PRESET_ID 0
#endif
#if FRESLEST_VGA_PRESET_ID == 25175
#define VGA_PRESET_KEY "preset25175"
#define VGA_PRESET_MARKER "FRESLEST_VIDEO:VGA25175_25175000"
#elif FRESLEST_VGA_PRESET_ID != 0
#error Unsupported VGA preset
#endif
static freslest_display_t output;
static freslest_vga_wiring_t wiring;
static bool boot_read,started,first_frame_ready;
static esp_lcd_panel_handle_t panel;
static uint8_t *fb[2];
static unsigned front,bounce_lines;
static bool pending;
static uint32_t queued_event;
static int64_t queued_us;
static volatile uint32_t frame_events,last_frame_us;
static uint32_t dropped;
static unsigned fit_percent=VGA_INITIAL_FIT(FRESLEST_VGA_PRESET_ID);
static uint32_t tune=VGA_DEFAULT,saved_tune=VGA_DEFAULT;
uint32_t freslest_vga_settings(void){return saved_tune;}
bool freslest_vga_apply(uint32_t value,bool save){
 if(!vga_tune_valid(value) || !started || output!=FRESLEST_DISPLAY_VGA)return false;
 const bool clock_changed=vga_clock(tune)!=vga_clock(value);
 if(clock_changed && esp_lcd_rgb_panel_set_pclk(panel,vga_clock(value))!=ESP_OK)return false;
 if(save){
  nvs_handle_t n;
  esp_err_t err=nvs_open("fl_video",NVS_READWRITE,&n);
  if(err==ESP_OK){
   err=nvs_set_u32(n,"vga_rgb1",value);
   if(err==ESP_OK)err=nvs_commit(n);
   nvs_close(n);
  }
  if(err!=ESP_OK){
   // A failed color-only save must not enqueue a clock change at VSYNC.
   if(clock_changed)esp_lcd_rgb_panel_set_pclk(panel,vga_clock(tune));
   return false;
  }
  saved_tune=value;
 }
 tune=value;
 vga_os_tune(tune,FL_PIN(D2)<0,FL_PIN(D0)<0);
 return true;
}
static volatile uint32_t vsyncs,last_vsync_us;
static uint32_t presentations;
static int64_t started_us;
static bool save_video_byte(const char *key,uint8_t value){
 nvs_handle_t n;esp_err_t e=nvs_open("fl_video",NVS_READWRITE,&n);
 if(e==ESP_OK){
  e=nvs_set_u8(n,key,value);
  if(e==ESP_OK && fl_board()->install_id && !strcmp(key,"output_v2"))
   e=nvs_set_u32(n,"display_id",fl_board()->install_id);
  if(e==ESP_OK)e=nvs_commit(n);
  nvs_close(n);
 }
 return e==ESP_OK;
}
bool freslest_video_save_output(freslest_display_t value){
 return ((value==FRESLEST_DISPLAY_LCD&&FL_HAS(LCD))||(value==FRESLEST_DISPLAY_VGA&&FL_HAS(VGA)))&&save_video_byte("output_v2",value);
}
freslest_vga_wiring_t freslest_video_wiring(void){return wiring;}
#if FRESLEST_VGA_PRESET_ID != 0
static bool save_preset_output(freslest_display_t value){
 nvs_handle_t n;esp_err_t e=nvs_open("fl_video",NVS_READWRITE,&n);
 if(e==ESP_OK){
  e=nvs_set_u8(n,"output_v2",value);
  if(e==ESP_OK)e=nvs_set_u8(n,VGA_PRESET_KEY,1);
  if(e==ESP_OK)e=nvs_commit(n);
  nvs_close(n);
 }
 return e==ESP_OK;
}
#endif
freslest_display_t freslest_video_boot_output(void){
 if(boot_read)return output;
 boot_read=true;wiring=(freslest_vga_wiring_t)fl_board()->wiring;uint8_t value=fl_board()->primary;nvs_handle_t n;
#if FRESLEST_VGA_PRESET_ID != 0
 bool preset_seen=false;
 puts(VGA_PRESET_MARKER);
#endif
 if(nvs_open("fl_video",NVS_READONLY,&n)==ESP_OK){video_read_output(n,&value);
  if(nvs_get_u32(n,"vga_rgb1",&tune)!=ESP_OK || !vga_tune_valid(tune))tune=VGA_DEFAULT;
  uint8_t fit=0;if(nvs_get_u8(n,"fit_pct",&fit)==ESP_OK&&fit>=80&&fit<=100&&fit%5==0)fit_percent=fit;
#if FRESLEST_VGA_PRESET_ID != 0
  uint8_t seen=0;preset_seen=nvs_get_u8(n,VGA_PRESET_KEY,&seen)==ESP_OK&&seen==1;
#endif
  nvs_close(n);}
 gpio_config_t c={.pin_bit_mask=1ULL<<FL_PIN(BACK),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
 gpio_config(&c);vTaskDelay(pdMS_TO_TICKS(5));
 if(!gpio_get_level(FL_PIN(BACK)))tune=VGA_DEFAULT;
 saved_tune=tune;
 bool recovery=FL_HAS(LCD) && !gpio_get_level(FL_PIN(BACK));
#if FRESLEST_VGA_PRESET_ID != 0
 if(!preset_seen && !fl_board()->install_id){
  // Consume each source-built preset once. BACK has priority on its first boot too.
  value=recovery?FRESLEST_DISPLAY_LCD:FRESLEST_DISPLAY_VGA;
  if(!save_preset_output((freslest_display_t)value))
   ESP_LOGW("video","VGA preset save failed; BACK still forces LCD recovery");
 }else
#endif
 if(recovery){value=FRESLEST_DISPLAY_LCD;
  if(!freslest_video_save_output(FRESLEST_DISPLAY_LCD))
   ESP_LOGW("video","LCD recovery output was not persisted");
 }
 if(!FL_HAS(LCD))value=FRESLEST_DISPLAY_VGA;
 if(!FL_HAS(VGA))value=FRESLEST_DISPLAY_LCD;
 output=value==FRESLEST_DISPLAY_VGA?FRESLEST_DISPLAY_VGA:FRESLEST_DISPLAY_LCD;return output;
}
freslest_display_t freslest_video_output(void){return output;}
unsigned freslest_video_fit(void){return fit_percent;}
bool freslest_video_save_fit(unsigned percent){
 if(percent<80||percent>100||percent%5)return false;
 if(!save_video_byte("fit_pct",percent))return false;
 fit_percent=percent;return true;
}
static bool IRAM_ATTR on_vsync(esp_lcd_panel_handle_t p,const esp_lcd_rgb_panel_event_data_t *event,void *ctx){
 (void)p;(void)event;(void)ctx;vsyncs++;last_vsync_us=(uint32_t)esp_timer_get_time();return false;
}
static bool IRAM_ATTR on_frame(esp_lcd_panel_handle_t p,const esp_lcd_rgb_panel_event_data_t *event,void *ctx){
 (void)p;(void)event;(void)ctx;frame_events++;last_frame_us=(uint32_t)esp_timer_get_time();return false;
}
bool freslest_video_begin(void){
 if(freslest_video_boot_output()!=FRESLEST_DISPLAY_VGA)return true;
 if(started)return true;
 const int8_t *pins=&fl_board()->gpio[FP_D0];
 vga_park_tft();
#ifdef FRESLEST_FMUI_VGA
 vga_os_tune(tune,pins[2]<0,pins[0]<0);
#endif
 esp_lcd_rgb_panel_config_t c={0};c.clk_src=LCD_CLK_SRC_DEFAULT;c.data_width=8;c.bits_per_pixel=8;c.num_fbs=2;
 // 20 refills per frame instead of 24. Both sizes divide 480 evenly and
 // keep an even number of DMA completions for the ping-pong buffers.
 c.bounce_buffer_size_px=VGA_WIDTH*24;
 // ESP-IDF 5.4 derives internal and external alignment from this burst size.
 c.dma_burst_size=64;
 c.hsync_gpio_num=FL_PIN(HS);c.vsync_gpio_num=FL_PIN(VS);c.pclk_gpio_num=-1;c.de_gpio_num=-1;c.disp_gpio_num=-1;
 for(int i=0;i<8;i++)c.data_gpio_nums[i]=pins[i];
 c.timings.pclk_hz=vga_clock(tune);c.timings.h_res=VGA_WIDTH;c.timings.v_res=VGA_HEIGHT;
 c.timings.hsync_pulse_width=96;c.timings.hsync_back_porch=48;c.timings.hsync_front_porch=16;
 c.timings.vsync_pulse_width=2;c.timings.vsync_back_porch=33;c.timings.vsync_front_porch=10;
 c.timings.flags.hsync_idle_low=0;c.timings.flags.vsync_idle_low=0;c.flags.fb_in_psram=1;
 esp_lcd_rgb_panel_event_callbacks_t callbacks={.on_vsync=on_vsync,.on_frame_buf_complete=on_frame};
 esp_err_t err=esp_lcd_new_rgb_panel(&c,&panel);
 if(err==ESP_ERR_NO_MEM){
  // Use the previous internal RAM budget on a fragmented heap.
  c.bounce_buffer_size_px=VGA_WIDTH*20;
  err=esp_lcd_new_rgb_panel(&c,&panel);
 }
 if(err!=ESP_OK)goto fail;
 bounce_lines=c.bounce_buffer_size_px/VGA_WIDTH;
 if(esp_lcd_rgb_panel_get_frame_buffer(panel,2,(void**)&fb[0],(void**)&fb[1])!=ESP_OK||!fb[0]||!fb[1])goto fail;
 memset(fb[0],0,VGA_WIDTH*VGA_HEIGHT);memset(fb[1],0,VGA_WIDTH*VGA_HEIGHT);front=0;pending=false;
 if(esp_lcd_rgb_panel_register_event_callbacks(panel,&callbacks,NULL)!=ESP_OK)goto fail;
 if(esp_lcd_panel_reset(panel)!=ESP_OK)goto fail;
#ifdef ESP_PLATFORM
 // Select a literal RGB332 byte stream, independent of a previous LCD mode.
 lcd_ll_enable_rgb_yuv_convert(&LCD_CAM,false);
 lcd_ll_reverse_dma_data_bit_order(&LCD_CAM,false);
 lcd_ll_swap_dma_data_byte_order(&LCD_CAM,false);
 lcd_ll_enable_swizzle(&LCD_CAM,false);
#endif
 if(esp_lcd_panel_init(panel)!=ESP_OK)goto fail;
 started_us=esp_timer_get_time();first_frame_ready=false;started=true;
 puts("FRESLEST_VGA:RAW332_C4_READY");
 // The same diagnostic is available in OS and Doom before any app palette.
 gpio_config_t keys={.pin_bit_mask=1ULL<<FL_PIN(RIGHT),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
 gpio_config(&keys);
 if(!gpio_get_level(FL_PIN(RIGHT)))freslest_video_color_test();
 ESP_LOGW("video","VGA 640x480 PCLK %u Hz, wiring %d",vga_clock(tune),(int)wiring);return true;
fail:
 if(panel){esp_lcd_panel_del(panel);panel=NULL;}fb[0]=fb[1]=NULL;pending=false;
 ESP_LOGE("video","VGA init failed. Hold BACK during reset for LCD.");return false;
}
bool freslest_video_healthy(void){return output==FRESLEST_DISPLAY_LCD||
 (started&&presentations&&vsyncs>=3&&frame_events>=3&&(uint32_t)((uint32_t)esp_timer_get_time()-last_frame_us)<500000&&(uint32_t)((uint32_t)esp_timer_get_time()-last_vsync_us)<500000);}
bool freslest_video_starting(void){
 if(output!=FRESLEST_DISPLAY_VGA||!started||first_frame_ready)return false;
 if(freslest_video_healthy()){first_frame_ready=true;return false;}
 return esp_timer_get_time()-started_us<10000000;
}
// on_frame fires after the driver has copied a complete frame to internal
// bounce buffers and selected its next source. Only then may we reuse the old
// PSRAM frame. A missing IRQ must never turn a timeout into buffer reuse.
static uint8_t *acquire_frame(bool wait){
 if(!started)return NULL;
 if(pending){
  while(frame_events==queued_event){
   if(esp_timer_get_time()-queued_us>=100000){
    // Request VBlank recovery without releasing the pending buffer.
    esp_lcd_rgb_panel_restart(panel);
    queued_us=esp_timer_get_time();
    dropped++;
    return NULL;
   }
   if(!wait)return NULL;
   vTaskDelay(pdMS_TO_TICKS(1));
  }
  front^=1;pending=false;
 }
 return fb[front^1];
}
static bool publish_frame(uint8_t *target){
 if(esp_lcd_panel_draw_bitmap(panel,0,0,VGA_WIDTH,VGA_HEIGHT,target)!=ESP_OK){dropped++;return false;}
 // Sample AFTER the driver's selection. If an IRQ races this read, waiting
 // one extra frame is safe; sampling before draw could release too early.
 queued_event=frame_events;queued_us=esp_timer_get_time();pending=true;presentations++;return true;
}
static void raw_test_pattern(uint8_t *target){
 memset(target,0,VGA_WIDTH*VGA_HEIGHT);
 // Literal bus bytes deliberately bypass all color packing and palettes.
 static const uint8_t bars[]={0xff,0xfc,0x1f,0x1c,0xe3,0xe0,0x03,0x00};
 for(int y=64;y<160;y++)for(int x=32;x<608;x++)target[y*VGA_WIDTH+x]=bars[(x-32)/72];
 for(int row=0;row<4;row++)for(int y=176+row*40;y<208+row*40;y++)for(int x=32;x<608;x++){
  unsigned step=(x-32)/72;
  target[y*VGA_WIDTH+x]=row==0?step<<5:row==1?step<<2:row==2?step>>1:(step<<5)|(step<<2)|(step>>1);
 }
 for(int y=336;y<392;y++)for(int x=32;x<608;x++)target[y*VGA_WIDTH+x]=(uint8_t)(1u<<((x-32)/72));
 // A small C4 identifier remains independent of the application's fonts.
 static const uint8_t glyphs[2][5]={{0x3e,0x41,0x41,0x41,0x22},{0x18,0x14,0x12,0x7f,0x10}};
 for(int g=0;g<2;g++)for(int x=0;x<5;x++)for(int y=0;y<7;y++)if(glyphs[g][x]&(1u<<y))
  for(int dy=0;dy<3;dy++)for(int dx=0;dx<3;dx++)target[(32+y*3+dy)*VGA_WIDTH+32+g*18+x*3+dx]=255;
}
bool freslest_video_color_test(void){
 if(output!=FRESLEST_DISPLAY_VGA||!started)return false;
 uint8_t *target=acquire_frame(true);if(!target)return false;
 raw_test_pattern(target);if(!publish_frame(target))return false;
 freslest_video_diagnostics();
 puts("FRESLEST_VGA:RAW332_C4 white yellow cyan green magenta red blue black; ramps R G B gray; bits D0..D7");
 int64_t deadline=esp_timer_get_time()+10000000;
 while(esp_timer_get_time()<deadline&&gpio_get_level(FL_PIN(BACK)))vTaskDelay(pdMS_TO_TICKS(20));
 return true;
}
static bool submit(const void *src,int w,int h,const uint32_t *pal,bool swap,bool cursor,int x,int y){
 if(!src||!vga_source_size(w,h))return false;
 uint8_t *target=acquire_frame(pal!=NULL);
 return target&&vga_convert_fit(target,src,w,h,pal,swap,cursor,x,y,fit_percent)&&publish_frame(target);
}
bool freslest_video_rgb565(const uint16_t *s,int w,int h,bool swap,bool cursor,int x,int y){return submit(s,w,h,NULL,swap,cursor,x,y);}
bool freslest_video_regions(const uint16_t *src,int w,int h,const fl_damage_t *damage,bool cursor,int x,int y){
 static fl_damage_t previous;
 static unsigned last,fit;
 static uint32_t last_tune;
 static int width,height;
 if(!src||!damage||!vga_source_size(w,h))return false;
 uint8_t *target=acquire_frame(false);
 if(!target)return false;
 // The writable buffer is one presentation behind the displayed buffer.
 // Also invalidate both histories after diagnostics, fit changes or a different producer.
 bool reset=!last||last!=presentations||fit!=fit_percent||width!=w||height!=h||last_tune!=tune;
 fl_damage_t update=*damage;
 if(reset||previous.full)update.full=true;
 else for(unsigned i=0;i<previous.count;++i){
  fl_rect_t r=previous.rect[i];
  fl_damage_add(&update,r.left,r.top,r.right-r.left,r.bottom-r.top);
 }
 if(update.full)vga_convert_fit(target,src,w,h,NULL,true,cursor,x,y,fit_percent);
 else vga_convert_regions(target,src,w,h,&update,cursor,x,y,fit_percent);
 if(!publish_frame(target)){last=0;return false;}
 previous=*damage;
 if(reset)previous.full=true;
 fit=fit_percent;width=w;height=h;last=presentations;last_tune=tune;
 return true;
}
void freslest_video_indexed(const uint8_t *s,int w,int h,const uint32_t *pal,bool cursor,int x,int y){if(pal)submit(s,w,h,pal,false,cursor,x,y);}
void freslest_video_doom_palette(const uint8_t *rgb888){if(rgb888)vga_doom_palette(rgb888);}
void freslest_video_doom(const uint8_t *indices,bool cursor,int x,int y){
 if(!indices)return;
 uint8_t *target=acquire_frame(true);
 if(target&&vga_convert_doom(target,indices,cursor,x,y,fit_percent))publish_frame(target);
}
void freslest_video_diagnostics(void){
 // Explicit diagnostics must remain available with the OS error-only log level.
 printf("output=%s RGB332 640x480 started=%u syncs=%lu images=%lu sync-age=%lu us healthy=%u dropped=%lu frames=%lu fit=%u%% wiring=%d H=%d V=%d rows=%u at_us=%lu\n",
 output==FRESLEST_DISPLAY_LCD?"LCD":"VGA",started,(unsigned long)vsyncs,(unsigned long)presentations,
 (unsigned long)((uint32_t)esp_timer_get_time()-last_vsync_us),freslest_video_healthy(),(unsigned long)dropped,(unsigned long)frame_events,fit_percent,(int)wiring,FL_PIN(HS),FL_PIN(VS),
 bounce_lines,(unsigned long)(uint32_t)esp_timer_get_time());
#ifdef ESP_PLATFORM
 if(started){
  // Take one read-only snapshot. A requested PCLK may still await VSYNC.
  const lcd_cam_lcd_clock_reg_t clk={.val=LCD_CAM.lcd_clock.val};
  printf("VGA CLOCK: target_hz=%u N=%u B=%u A=%u MO=%u\n",vga_clock(tune),
    (unsigned)clk.lcd_clkm_div_num,(unsigned)clk.lcd_clkm_div_b,(unsigned)clk.lcd_clkm_div_a,
    clk.lcd_clk_equ_sysclk?1u:1u+clk.lcd_clkcnt_n);
  const int8_t *pins=&fl_board()->gpio[FP_D0];
  uint64_t mask=(1ULL<<FL_PIN(HS))|(1ULL<<FL_PIN(VS));
  for(unsigned bit=0;bit<8;++bit){
   int pin=pins[bit];if(pin<0)continue;mask|=1ULL<<pin;
   printf("VGA ROUTE: D%u GPIO%d signal=%u expected=%u invert=%u\n",bit,pin,
     (unsigned)GPIO.func_out_sel_cfg[pin].func_sel,(unsigned)(LCD_DATA_OUT0_IDX+bit),
     (unsigned)GPIO.func_out_sel_cfg[pin].inv_sel);
  }
  printf("VGA REG: lcd_user=0x%08lx rgb_yuv=0x%08lx\n",
    (unsigned long)LCD_CAM.lcd_user.val,(unsigned long)LCD_CAM.lcd_rgb_yuv.val);
  gpio_dump_io_configuration(stdout,mask);
 }
#endif
}

// Overlay only inside the writable buffer. A complete repaint initializes
// each back buffer once per gesture. Subsequent moves touch its old border,
// the old pointer and the new border/pointer. No canvas writes or PSRAM copy.
static void outline(uint8_t *fb0,fl_rect_t r){
 for(int x=r.left;x<r.right;x++){
  fb0[r.top*640+x]^=255;
  if(r.bottom-r.top>1)fb0[(r.bottom-1)*640+x]^=255;
 }
 for(int y=r.top+1;y<r.bottom-1;y++){
  fb0[y*640+r.left]^=255;
  if(r.right-r.left>1)fb0[y*640+r.right-1]^=255;
 }
}
bool freslest_video_drag(const uint16_t *src,int x,int y,int w,int h,int cx,int cy){
 static struct {fl_rect_t edge;int x,y;uint32_t seen;} history[2];
 static uint32_t last_drag,last_tune;
 static unsigned last_fit;
 if(last_drag!=presentations||last_tune!=tune||last_fit!=fit_percent)history[0].seen=history[1].seen=0;
 if(!src || x<0 || y<0 || w<2 || h<2 || w>640-x || h>480-y)return false;
 uint8_t *dest=acquire_frame(false);if(!dest)return false;
 unsigned slot=front^1;
 vga_viewport_t v=vga_viewport(fit_percent);
 vga_axis_t ax=vga_axis(VGA_WIDTH,v.w,v.w==VGA_WIDTH);
 vga_axis_t ay=vga_axis(VGA_HEIGHT,v.h,v.h==VGA_HEIGHT);
 fl_rect_t edge={v.x+vga_edge(ax,x),v.y+vga_edge(ay,y),
                 v.x+vga_edge(ax,x+w),v.y+vga_edge(ay,y+h)};
 if(!history[slot].seen || presentations-history[slot].seen!=1){
  vga_convert_fit(dest,src,640,480,NULL,true,true,cx,cy,fit_percent);
 }else{
  outline(dest,history[slot].edge);
  fl_damage_t region={0};
  fl_damage_add(&region,history[slot].x,history[slot].y,FRESLEST_CURSOR_W,FRESLEST_CURSOR_H);
  vga_convert_regions(dest,src,640,480,&region,true,cx,cy,fit_percent);
 }
 outline(dest,edge);
 if(!publish_frame(dest)){history[slot].seen=0;return false;}
 last_tune=tune;last_fit=fit_percent;
 history[slot].edge=edge;history[slot].x=cx;history[slot].y=cy;history[slot].seen=last_drag=presentations;
 return true;
}
