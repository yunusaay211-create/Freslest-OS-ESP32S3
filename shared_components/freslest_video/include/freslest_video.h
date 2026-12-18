// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include "freslest_damage.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Value 1 was composite AV and is deliberately never reused.
typedef enum { FRESLEST_DISPLAY_LCD=0, FRESLEST_DISPLAY_VGA=2 } freslest_display_t;
// NVS must already be initialized. Physical BACK during reset forces LCD.
freslest_display_t freslest_video_boot_output(void);
freslest_display_t freslest_video_output(void);
bool freslest_video_save_output(freslest_display_t output);
// GPIO numbers identify the ESP pins before the VGA resistor network.
typedef enum {
    FRESLEST_VGA_DAC332, FRESLEST_VGA_39_40_42, FRESLEST_VGA_39_2_8,
    FRESLEST_VGA_DAC331, FRESLEST_VGA_WIRING_COUNT
} freslest_vga_wiring_t;
freslest_vga_wiring_t freslest_video_wiring(void);
bool freslest_video_begin(void);
// Direct physical RGB332 test, ten seconds or BACK; no palette or NVS writes.
bool freslest_video_color_test(void);
bool freslest_video_healthy(void);
bool freslest_video_starting(void);
void freslest_video_diagnostics(void);
unsigned freslest_video_fit(void);
uint32_t freslest_vga_settings(void);
bool freslest_vga_apply(uint32_t value,bool save);
bool freslest_video_drag(const uint16_t *src,int x,int y,int w,int h,int cx,int cy);
bool freslest_video_save_fit(unsigned percent);
// Dedicated Doom protocol: original PLAYPAL RGB triplets and 320x240 indices.
void freslest_video_doom_palette(const uint8_t *rgb888);
void freslest_video_doom(const uint8_t *indices,bool cursor,int x,int y);
// Same RGB565 source framebuffer as the LCD; input storage is never modified.
bool freslest_video_rgb565(const uint16_t *src,int width,int height,bool swapped,
                          bool cursor,int x,int y);
// Damage since the last accepted RGB565 frame, including old and new cursor bounds.
bool freslest_video_regions(const uint16_t *src,int width,int height,const fl_damage_t *damage,
                           bool cursor,int x,int y);
// Doom palette: 0x00BBGGRR.
void freslest_video_indexed(const uint8_t *src,int width,int height,
                           const uint32_t *palette,bool cursor,int x,int y);
#ifdef __cplusplus
}
#endif
