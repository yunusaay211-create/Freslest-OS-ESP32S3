// SPDX-License-Identifier: MIT
#pragma once
#include "freslest_video.h"
#include "../../../common/board/fl_board.h"
#include "driver/gpio.h"
#include "nvs.h"

static inline void video_read_output(nvs_handle_t n, uint8_t *value) {
    if(fl_board()->install_id) {
        uint32_t saved=0;
        if(nvs_get_u32(n,"display_id",&saved)!=ESP_OK || saved!=fl_board()->install_id)return;
    }
    nvs_get_u8(n,"output_v2",value);
}
static inline void vga_park_tft(void) {
    if(!FL_HAS(LCD))return;
    // Keep the inactive TFT deselected before LCD_CAM takes over shared pins.
    int cs=FL_PIN(TFT_CS),bl=FL_PIN(BL),rst=FL_PIN(RST);
    bool park=true;
    for(int i=FP_D0;i<=FP_VS;i++)if(fl_board()->gpio[i]==rst)park=false;
    gpio_config_t cfg={.pin_bit_mask=(1ULL<<bl)|(1ULL<<cs)|(park?1ULL<<rst:0),.mode=GPIO_MODE_OUTPUT};
    gpio_set_level(bl,0);gpio_set_level(cs,1);
    if(park)gpio_set_level(rst,0);
    gpio_config(&cfg);
}
