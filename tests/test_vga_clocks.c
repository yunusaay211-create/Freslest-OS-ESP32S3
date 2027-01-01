// SPDX-License-Identifier: MIT
// One process per cold boot. Only the driver and board are simulated.
#include <stdio.h>
#include "vga_host.h"
#ifdef DOOM_RGB332_WORDS
#include "../Doom/components/freslest_video/doom_video.c"
#else
#include "../shared_components/freslest_video/freslest_video.c"
#endif

static const unsigned hz[] = {25175000, 24000000, 25000000, 26000000};
static uint32_t preset(unsigned i) { return VGA_DEFAULT | (i << 16); }

static void check_panel(unsigned slot, unsigned lines) {
    const esp_lcd_rgb_panel_config_t *c = &saved_config;
    const typeof(c->timings) *t = &c->timings;
    assert(c->clk_src == LCD_CLK_SRC_DEFAULT && (unsigned)t->pclk_hz == hz[slot]);
    assert(t->h_res == 640 && t->hsync_front_porch == 16 &&
           t->hsync_pulse_width == 96 && t->hsync_back_porch == 48);
    assert(t->v_res == 480 && t->vsync_front_porch == 10 &&
           t->vsync_pulse_width == 2 && t->vsync_back_porch == 33);
    assert(!t->flags.hsync_idle_low && !t->flags.vsync_idle_low);
    assert(c->pclk_gpio_num == -1 && c->de_gpio_num == -1);
    assert(c->hsync_gpio_num == 47 && c->vsync_gpio_num == 48);
    const int pins[] = {41,8,13,14,2,42,40,39};
    for (unsigned i=0; i<16; ++i)
        assert(c->data_gpio_nums[i] == (i<8 ? pins[i] : -1));
    assert(!vga_frame_pair(NULL,host_back,sizeof(host_pixel_t)));
    assert(!vga_frame_pair(host_fb,host_fb+4,sizeof(host_pixel_t)));
    assert(vga_frame_pair(host_back,host_fb,sizeof(host_pixel_t)));
    assert(c->data_width == 8 * sizeof(host_pixel_t) && c->bits_per_pixel == c->data_width);
    assert(c->num_fbs == 2 && c->flags.fb_in_psram && fb[0] != fb[1]);
    assert(c->bounce_buffer_size_px == 640 * lines && c->dma_burst_size == 64);
    assert((640 * lines * sizeof(host_pixel_t)) % c->dma_burst_size == 0);
    assert(480 % (2 * lines) == 0 && panels == 1 && creates == 1 + low_memory);
    assert(host_clock_hz == hz[slot] && !host_clock_pending);
}

static void check_pattern(host_pixel_t *pixels) {
    const unsigned bars[] = {255,252,31,28,227,224,3,0};
    const unsigned gray[] = {0,0x24,0x49,0x6d,0x92,0xb6,0xdb,255};
    // Compare each complete scanline to an independent row, including
    // the first line after black and the last one before the next gap.
    const unsigned first[] = {64,176,216,256,296,336};
    const unsigned height[] = {96,32,32,32,32,56};
    host_pixel_t row[640] = {0};
    for (unsigned line=0; line<32; ++line)
        assert(!memcmp(row,pixels+640*line,sizeof(row)));
    unsigned y=53; // Skip the C4 identifier.
    for (unsigned band=0; band<6; ++band) {
        memset(row,0,sizeof(row));
        for (; y<first[band]; ++y) assert(!memcmp(row,pixels+640*y,sizeof(row)));
        for (unsigned i=0; i<8; ++i) {
            const unsigned code[] = {bars[i],i<<5,i<<2,i/2,gray[i],1u<<i};
            for (unsigned x=0; x<72; ++x) row[32+i*72+x]=code[band];
        }
        for (; y<first[band]+height[band]; ++y)
            assert(!memcmp(row,pixels+640*y,sizeof(row)));
    }
    for (; y<480; ++y)
        for (unsigned x=0; x<640; ++x) {
            unsigned code = 0;
            if (y>=400 && y<464 && x>=32 && x<608)
                code = (((y-400)>>3)<<5) | ((x-32)/18);
            assert(pixels[y*640+x]==code);
        }
}

static void check_palette(void) {
    static uint8_t indices[320*240];
    for (unsigned i = 0; i < 256; ++i) indices[i] = i;
    // Independent sweeps of each RGB888 channel, plus a complete gray ramp.
    for (unsigned mask = 1; mask <= 7; ++mask) {
        uint8_t rgb[768];
        uint32_t pal[256];
        for (unsigned i = 0; i < 256; ++i) {
            uint8_t *p = rgb + 3*i;
            for (int j = 0; j < 3; ++j) p[j] = mask & (1u << j) ? i : 0;
            pal[i] = p[0] | (p[1] << 8) | (p[2] << 16);
        }
#ifdef DOOM_RGB332_WORDS
        (void)pal;
        freslest_video_doom_palette(rgb);
        assert(doom_vga_try_present(indices,false,0,0));
#else
        freslest_video_indexed(indices,320,240,pal,false,0,0);
#endif
        assert(pending);
        host_frame();
        for (unsigned i = 0; i < 256; ++i) {
            uint8_t *p = rgb + 3*i;
            unsigned code = (p[0] & 224) | ((p[1] >> 3) & 28) | (p[2] >> 6);
            for (int y = 0; y < 2; ++y)
                for (int x = 0; x < 2; ++x)
                    assert(host_active[640*y + i*2 + x] == code);
        }
    }
}

#ifndef DOOM_RGB332_WORDS
static void check_transition(unsigned from, unsigned to) {
    const uint32_t a = preset(from), b = preset(to);
    const uint16_t pixel = 0xffff;
    assert(freslest_vga_settings() == a && host_clock_hz == hz[from]);
    assert(freslest_video_rgb565(&pixel,1,1,false,false,0,0));
    host_pixel_t *selected = host_selected;
    unsigned calls = host_clock_requests;
    assert(freslest_vga_apply(b,false));
    assert(host_clock_requests == calls + (from != to));
    assert(host_clock_hz == hz[from] && freslest_vga_settings() == a);
    host_vsync();
    assert(host_clock_hz == hz[to] && !host_clock_pending && pending);
    assert(!acquire_frame(false) && host_selected == selected);
    host_complete();
    assert(acquire_frame(false) != selected && host_active == selected);
    assert(panels == 1 && fb[0] == host_fb && fb[1] == host_back);
    assert(freslest_vga_apply(b,true) && stored_rgb == b);
    assert(!host_clock_pending && freslest_vga_settings() == b);
    check_palette();
    // Cancel a new preview before VSYNC. The final request wins.
    assert(freslest_vga_apply(a,false) && freslest_vga_apply(b,false));
    host_frame();
    assert(host_clock_hz == hz[to] && !host_clock_pending);
    assert(freslest_vga_apply(a,true));
    host_frame();
    assert(host_clock_hz == hz[from] && stored_rgb == a && !host_restarts);
}

static void check_errors(unsigned slot) {
    const uint32_t a = preset(slot), b = preset((slot+1)%4);
    host_clock_failure = true;
    assert(!freslest_vga_apply(b,true));
    host_clock_failure = false;
    assert(tune == a && stored_rgb == a && !host_clock_pending);
    nvs_failure = 1;
    unsigned calls = host_clock_requests;
    assert(!freslest_vga_apply(a | 1u,true)); // color-only failed write
    assert(host_clock_requests == calls && !host_clock_pending);
    assert(!freslest_vga_apply(b,true)); // failed write after clock change
    assert(host_clock_requests == calls+2 && requested_hz == hz[slot]);
    host_frame();
    assert(host_clock_hz == hz[slot] && tune == a && stored_rgb == a);
    nvs_failure = 0;
    assert(!freslest_vga_apply(a | (4u << 16),true));
}
#endif

static void check_stall(void) {
    const uint16_t pixel = 0x001f;
    assert(freslest_video_rgb565(&pixel,1,1,false,false,0,0));
    host_pixel_t *selected = host_selected;
    host_events = false;
    now_us += 100001;
    assert(!freslest_video_rgb565(&pixel,1,1,false,false,0,0));
    assert(host_restarts == 1 && pending && selected == host_selected);
    host_vsync();
    assert(pending && host_selected == selected);
    host_complete();
    assert(freslest_video_rgb565(&pixel,1,1,false,false,0,0));
    assert(host_selected != selected && host_active == selected);
}

// Check the entire native raster, including single-pixel edges and all corners.
static void check_native_pixels(void) {
#ifdef DOOM_RGB332_WORDS
    static uint8_t indices[320*240], rgb[768];
    for (unsigned i=0; i<256; ++i) {
        rgb[3*i] = i & 0xe0;
        rgb[3*i+1] = (i & 0x1c) << 3;
        rgb[3*i+2] = (i & 3) << 6;
    }
    for (unsigned y=0; y<240; ++y)
        for (unsigned x=0; x<320; ++x)
            indices[320*y+x] = (uint8_t)(x*37 + y*59);
    doom_rgb332_palette(rgb);
    assert(doom_rgb332_frame(host_back,indices,false,0,0,100));
    for (unsigned y=0; y<480; ++y)
        for (unsigned x=0; x<640; ++x)
            assert(host_back[640*y+x] == indices[320*(y/2) + x/2]);
#else
    static uint16_t pixels[640*480];
    for (unsigned swap=0; swap<2; ++swap) {
        for (unsigned y=0; y<480; ++y)
            for (unsigned x=0; x<640; ++x) {
                uint16_t c = (x&1 ? 0xf800 : 0) | (y&1 ? 0x07e0 : 0) |
                             (x==y || x==639-y ? 0x001f : 0);
                pixels[640*y+x] = swap ? __builtin_bswap16(c) : c;
            }
        assert(vga_convert_fit(host_back,pixels,640,480,NULL,swap,false,0,0,100));
        for (unsigned y=0; y<480; ++y)
            for (unsigned x=0; x<640; ++x) {
                unsigned expected = (x&1 ? 0xe0 : 0) | (y&1 ? 0x1c : 0) |
                                    (x==y || x==639-y ? 3 : 0);
                assert(host_back[640*y+x] == expected);
            }
    }
#endif
}

// The clock nibble must never affect color gains, mode, or limited wiring.
// Compare all pixels, including the high byte on Doom and the safe-area border.
static void check_color_modes(unsigned fit) {
    static host_pixel_t baseline[640*480], frame[640*480];
    static uint8_t indices[320*240], rgb[768];
    static uint32_t pal[256];
    const unsigned gains[] = {0xaaa0,0x5af0,0xf950};
    for (unsigned i=0;i<sizeof(indices);++i) indices[i]=(uint8_t)i;
    for (unsigned i=0;i<256;++i) {
        rgb[3*i]=i;
        rgb[3*i+1]=255-i;
        rgb[3*i+2]=i*37;
        pal[i]=rgb[3*i] | (rgb[3*i+1]<<8) | (rgb[3*i+2]<<16);
    }
#ifdef DOOM_RGB332_WORDS
    (void)pal;
    doom_rgb332_palette(rgb);
#endif
    for (unsigned wiring=0;wiring<3;++wiring)
        for (unsigned mode=0;mode<4;++mode)
            for (unsigned g=0;g<sizeof(gains)/sizeof(gains[0]);++g)
                for (unsigned slot=0;slot<4;++slot) {
                    uint32_t setting=(slot<<16)|gains[g]|mode;
                    bool single_rg=wiring==2, single_blue=wiring!=0;
#ifdef DOOM_RGB332_WORDS
                    doom_rgb332_tune(setting,single_rg,single_blue);
                    assert(doom_rgb332_frame(frame,indices,false,0,0,fit));
#else
                    vga_os_tune(setting,single_rg,single_blue);
                    assert(vga_convert_fit(frame,indices,320,240,pal,false,false,0,0,fit));
#endif
                    if (!slot) memcpy(baseline,frame,sizeof(frame));
                    else assert(!memcmp(baseline,frame,sizeof(frame)));
                }
    // The last mode has reduced depth and non-neutral gains.
    raw_test_pattern(frame);
    check_pattern(frame);
}

int main(int argc,char **argv) {
    assert(argc == 3 || argc == 4);
    unsigned slot = atoi(argv[1]), lines = atoi(argv[2]);
    assert(slot < 4 && (lines == 24 || lines == 20));
#ifndef DOOM_RGB332_WORDS
    low_memory = lines == 20;
#endif
    stored_v2 = 2;
    stored_preset25175 = 1;
    stored_fit = argc == 4 ? atoi(argv[3]) : -1;
    stored_rgb = preset(slot);
    assert(freslest_video_begin() && output == FRESLEST_DISPLAY_VGA);
    check_panel(slot,lines);
    if (argc == 4) {
        raw_test_pattern(host_back);
        check_pattern(host_back);
        unsigned expected = stored_fit >= 80 && stored_fit <= 100 && stored_fit%5 == 0
                            ? (unsigned)stored_fit : 100u;
        assert(freslest_video_fit() == expected && stored_fit == atoi(argv[3]));
        return 0;
    }
    assert(freslest_video_fit() == 100 && stored_fit == -1);
    check_native_pixels();
    raw_test_pattern(host_back);
    check_pattern(host_back);
    check_palette();
#ifndef DOOM_RGB332_WORDS
    check_errors(slot);
    for (unsigned to = 0; to < 4; ++to) check_transition(slot,to);
#endif
    check_stall();
    if (!slot) for (unsigned fit=80; fit<=100; fit+=5) check_color_modes(fit);
    freslest_video_diagnostics();
    printf("PASS %d-bit DMA, %u rows, %u Hz\n",saved_config.data_width,lines,hz[slot]);
}
