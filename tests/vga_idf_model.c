// SPDX-License-Identifier: MIT
// Host-only adapter for the ESP-IDF 5.4.4 RGB driver. No device I/O.
// Actual IDF functions are extracted locally by run_vga_idf_tests.py.
#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "hal/assert.h"
#include "hal/hal_utils.h"
#include "vga_tuning.h"

#define CONFIG_IDF_TARGET_ESP32S3 1
#define CONFIG_LCD_RGB_RESTART_IN_VSYNC 0
#define RGB_LCD_NEEDS_SEPARATE_RESTART_LINK 1
#define RGB_LCD_PANEL_BOUNCE_BUF_NUM 2
#define IRAM_ATTR
#define HAL_EARLY_LOGD(...) ((void)0)
#define HAL_FORCE_MODIFY_U32_REG_FIELD(reg, field, val) ((reg).field=(val))
#define ESP_RETURN_ON_FALSE(expr,err,...) do { if(!(expr)) return err; } while (0)
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 1
#define ESP_ERR_INVALID_ARG 2
#define __containerof(panel,type,member) ((type *)(panel))
#define unlikely(x) (x)
#define LCD_CLOCK_SRC_ATOMIC() if (true)
#define portENTER_CRITICAL(...) ((void)0)
#define portEXIT_CRITICAL(...) ((void)0)
#define portENTER_CRITICAL_ISR(...) ((void)0)
#define portEXIT_CRITICAL_ISR(...) ((void)0)
#define portYIELD_FROM_ISR() assert(0)
#define esp_cache_msync(...) assert(0)
#define Cache_Start_DCache_Preload(...) ((void)0)
#define lcd_ll_get_interrupt_status(dev) LCD_LL_EVENT_VSYNC_END
#define lcd_ll_clear_interrupt_status(dev,flags) ((void)0)
#define lcd_ll_fifo_reset(dev) (++fifo_resets)
#define gdma_reset(chan) (++dma_resets)
#define gdma_link_get_head_addr(link) (link)
#define gdma_start(chan,link) do { assert((link)==17); ++dma_starts; } while (0)

typedef struct {
    struct { unsigned lcd_clkm_div_num, lcd_clkm_div_a, lcd_clkm_div_b,
                      lcd_clk_equ_sysclk, lcd_clkcnt_n; } lcd_clock;
    struct { unsigned lcd_hb_front, lcd_va_height, lcd_vt_height; } lcd_ctrl;
    struct { unsigned lcd_vb_front, lcd_ha_width, lcd_ht_width; } lcd_ctrl1;
    struct { unsigned lcd_hsync_width, lcd_vsync_width, lcd_hsync_idle_pol,
                      lcd_vsync_idle_pol, lcd_de_idle_pol; } lcd_ctrl2;
} lcd_cam_dev_t;
typedef struct { lcd_cam_dev_t *dev; } lcd_hal_context_t;
typedef int esp_err_t, gdma_channel_handle_t, gdma_event_data_t;
typedef void *esp_lcd_panel_handle_t;
typedef bool (*esp_lcd_rgb_panel_frame_buf_complete_cb_t)(void *,void *,void *);
typedef struct {
    int base;
    struct { bool stream_mode,need_update_pclk,need_restart,bb_behind_cache,fb_behind_cache; } flags;
    struct { unsigned pclk_hz; } timings;
    lcd_hal_context_t hal;
    unsigned src_clk_hz;
    int fb_bits_per_pixel, bb_size, fb_size, bounce_pos_px;
    unsigned bb_eof_count, expect_eof_count, bb_fb_index, cur_fb_index, num_fbs;
    int dma_restart_link;
    uint8_t *fbs[2], *bounce_buffer[2];
    void *user_ctx;
    esp_lcd_rgb_panel_frame_buf_complete_cb_t on_vsync, on_frame_buf_complete;
    bool (*on_bounce_empty)(void *,void *,int,int,void *);
} esp_rgb_panel_t;

static unsigned dma_starts, dma_resets, fifo_resets, completed, vsyncs;
#include "idf_rgb_functions.h"

static bool complete(void *panel, void *event, void *ctx) {
    esp_rgb_panel_t *p = panel;
    assert(p->bb_fb_index == p->cur_fb_index && p->bounce_pos_px == 0);
    ++completed;
    return false;
}
static bool sync_event(void *panel, void *event, void *ctx) {
    ++vsyncs;
    return false;
}

static void check_stream(unsigned from, unsigned to, int rows, int bytes) {
    _Alignas(64) static uint8_t frames[2][640*480*2], blocks[2][640*20*2];
    lcd_cam_dev_t dev = {0};
    esp_rgb_panel_t p = {
        .flags = {.stream_mode=true, .fb_behind_cache=true}, .src_clk_hz=160000000,
        .hal = {&dev}, .fb_bits_per_pixel=bytes*8, .bb_size=rows*640*bytes,
        .fb_size=640*480*bytes, .expect_eof_count=480/rows, .num_fbs=2,
        .fbs = {frames[0],frames[1]}, .bounce_buffer = {blocks[0],blocks[1]},
        .on_frame_buf_complete=complete, .on_vsync=sync_event, .dma_restart_link=17
    };
    dma_starts=dma_resets=fifo_resets=completed=vsyncs=0;
    hal_utils_clk_div_t div = {0};
    p.timings.pclk_hz = lcd_hal_cal_pclk_freq(&p.hal,p.src_clk_hz,from,&div);
    lcd_ll_set_group_clock_coeff(&dev,div.integer,div.denominator,div.numerator);
    // Distinguish pixels, rows and frames, including the unused upper byte.
    for (int f=0; f<2; ++f)
        for (int y=0; y<480; ++y)
            for (int x=0; x<640; ++x) {
                unsigned pos=(640*y+x)*bytes;
                frames[f][pos]=(uint8_t)(x*37+y*53+(y>>8)*11+f*113);
                if (bytes==2) frames[f][pos+1]=0;
            }
    for (int i=0; i<2; ++i) {
        lcd_rgb_panel_fill_bounce_buffer(&p,blocks[i]);
        assert(!memcmp(blocks[i],frames[0]+i*p.bb_size,p.bb_size));
    }
    assert(esp_lcd_rgb_panel_set_pclk(&p.base,to) == ESP_OK);
    assert(p.flags.need_update_pclk && dev.lcd_clock.lcd_clkm_div_a == div.denominator);
    p.cur_fb_index=1;
    for (unsigned i=0; i<p.expect_eof_count; ++i) {
        lcd_rgb_panel_eof_handler(0,NULL,&p);
        unsigned frame=(i+2)/p.expect_eof_count, chunk=(i+2)%p.expect_eof_count;
        assert(!memcmp(blocks[i%2],frames[frame]+chunk*p.bb_size,p.bb_size));
    }
    assert(completed == 1 && !vsyncs);
    rgb_lcd_default_isr_handler(&p);
    assert(!p.flags.need_update_pclk && vsyncs == 1 && !dma_starts && !p.bb_eof_count);
    unsigned expected = lcd_hal_cal_pclk_freq(&p.hal,p.src_clk_hz,to,&div);
    assert(p.timings.pclk_hz==expected && dev.lcd_clock.lcd_clkm_div_num==div.integer &&
           dev.lcd_clock.lcd_clkm_div_b==div.numerator && dev.lcd_clock.lcd_clkm_div_a==div.denominator);
    // Force an EOF deficit while switching back, with a desynchronized read index.
    for (unsigned i=0; i<p.expect_eof_count-4; ++i) lcd_rgb_panel_eof_handler(0,NULL,&p);
    assert(esp_lcd_rgb_panel_set_pclk(&p.base,from)==ESP_OK);
    rgb_lcd_default_isr_handler(&p);
    assert(dma_starts==1 && completed==1 && p.bounce_pos_px==2*rows*640);
    for (int i=0; i<2; ++i)
        assert(!memcmp(blocks[i],frames[1]+i*p.bb_size,p.bb_size));
    assert(p.timings.pclk_hz == lcd_hal_cal_pclk_freq(&p.hal,p.src_clk_hz,from,&div));
    // Explicit watchdog restart waits for VSYNC, even with a full EOF count.
    for (unsigned i=0; i<p.expect_eof_count; ++i) lcd_rgb_panel_eof_handler(0,NULL,&p);
    assert(esp_lcd_rgb_panel_restart(&p.base)==ESP_OK && dma_starts==1);
    rgb_lcd_default_isr_handler(&p);
    assert(vsyncs==3 && completed==2 && dma_starts==2 && dma_resets==2 && fifo_resets==2);
    assert(!p.flags.need_restart && p.bb_fb_index==1 && p.fbs[0]==frames[0] && p.fbs[1]==frames[1]);
}

int main(void) {
    unsigned valid=0;
    for (unsigned slot=0; slot<16; ++slot) {
        uint32_t code = VGA_DEFAULT | (slot<<16);
        if (!vga_tune_valid(code)) continue;
        unsigned target = vga_clock(code);
        valid++;
        lcd_cam_dev_t dev = {0};
        lcd_hal_context_t hal = {&dev};
        hal_utils_clk_div_t div = {0};
        unsigned hz=lcd_hal_cal_pclk_freq(&hal,160000000,target,&div);
        assert(!dev.lcd_clock.lcd_clk_equ_sysclk && dev.lcd_clock.lcd_clkcnt_n==1);
        lcd_ll_set_horizontal_timing(&dev,96,48,640,16);
        lcd_ll_set_vertical_timing(&dev,2,33,480,10);
        lcd_ll_set_idle_level(&dev,true,true,false);
        assert(dev.lcd_ctrl1.lcd_ht_width==799 && dev.lcd_ctrl.lcd_vt_height==524);
        assert(dev.lcd_ctrl1.lcd_ha_width==639 && dev.lcd_ctrl.lcd_va_height==479);
        assert(dev.lcd_ctrl2.lcd_hsync_width==95 && dev.lcd_ctrl2.lcd_vsync_width==1);
        assert(dev.lcd_ctrl.lcd_hb_front==143 && dev.lcd_ctrl1.lcd_vb_front==34);
        assert(dev.lcd_ctrl2.lcd_hsync_idle_pol && dev.lcd_ctrl2.lcd_vsync_idle_pol);
        printf("%u %u %u %u %u %u %u\n",slot,target,div.integer,div.numerator,
               div.denominator,dev.lcd_clock.lcd_clkcnt_n+1,hz);
        for (unsigned dest=0; dest<4; ++dest) {
            unsigned to=vga_clock(VGA_DEFAULT | (dest<<16));
            check_stream(target,to,24,1);
            check_stream(target,to,20,1);
            // Stress the 16-bit transport too. The game only selects PCLK at boot.
            check_stream(target,to,20,2);
        }
    }
    assert(valid==4);
}
