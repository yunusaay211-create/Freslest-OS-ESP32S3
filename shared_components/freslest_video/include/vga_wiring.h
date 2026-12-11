// SPDX-License-Identifier: MIT
#pragma once
#include "freslest_video.h"
#include "driver/gpio.h"
#include "nvs.h"

#define FRESLEST_VGA_WIRING_KEY "vga_wiring"

// LCD_CAM data bit to GPIO. Both OS byte DMA and Doom word DMA put RGB332
// on D0..D7. Unused lines must stay disconnected at the peripheral matrix.
static const int8_t vga_data_pins[FRESLEST_VGA_WIRING_COUNT][8]={
 {41,8,13,14,2,42,40,39},       // Full V1.0 resistor DAC.
 {-1,42,-1,-1,40,-1,-1,39},    // R/G/B on GPIO39/40/42.
 {-1,8,-1,-1,2,-1,-1,39},      // R/G/B on the V1.0 channel MSBs.
 {-1,8,13,14,2,42,40,39}       // Full ladder except B0, shared with TFT BL.
};

static inline freslest_vga_wiring_t vga_read_wiring(nvs_handle_t handle){
 uint8_t saved;
 if(nvs_get_u8(handle,FRESLEST_VGA_WIRING_KEY,&saved)==ESP_OK && saved<FRESLEST_VGA_WIRING_COUNT)
  return (freslest_vga_wiring_t)saved;
 return FRESLEST_VGA_DAC332;
}

static inline void vga_park_tft(const int8_t pins[8]){
 // With R39/G40/B42 the LCD has its own reset and backlight, parked low.
 // Latch output levels before enabling the pins. The full DAC remaps GPIO41.
 bool park_reset=pins[1]!=8;
 gpio_config_t cfg={.pin_bit_mask=(1ULL<<41)|(1ULL<<10)|(park_reset?1ULL<<8:0),.mode=GPIO_MODE_OUTPUT};
 gpio_set_level(41,0);gpio_set_level(10,1);
 if(park_reset)gpio_set_level(8,0);
 gpio_config(&cfg);
}
