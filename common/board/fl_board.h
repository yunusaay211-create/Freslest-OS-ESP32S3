// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// ABI 1, shared by both images. Installer is the only record author.
enum { FP_MOSI,FP_SCK,FP_MISO,FP_SD_CS, FP_TFT_CS,FP_DC,FP_RST,FP_BL,
       FP_D0,FP_D1,FP_D2,FP_D3,FP_D4,FP_D5,FP_D6,FP_D7,FP_HS,FP_VS,
       FP_RX,FP_TX,FP_PWM,FP_DHT,FP_BAT, FP_UP,FP_DOWN,FP_LEFT,FP_RIGHT,FP_OK,FP_BACK,FP_FIRE,FP_COUNT };
enum { FB_SD=1, FB_DF=2, FB_PWM=4, FB_DHT=8, FB_BAT=16, FB_LCD=32, FB_VGA=64 };
enum { FB_ADDRESS=0x12000, FB_SECTOR=4096, FB_SUBTYPE=0x41 };
#define FB_NAME "fl_board"
typedef struct {
    uint8_t magic[4],version,size,enabled,wiring;
    int8_t gpio[FP_COUNT];
    uint8_t primary,reserved;
    uint32_t install_id,crc;
} fl_board_t;
#define FL_BOARD_DEFAULT { {'F','L','G','P'},1,48,127,0, \
  {11,12,46,0, 10,9,8,41, 41,8,13,14,2,42,40,39,47,48, \
   17,18,21,38,1, 4,5,6,7,15,16,3}, 0,0,0,0 }
#if defined(ESP_PLATFORM) || defined(FL_BOARD_TEST)
void fl_board_boot(void);
const fl_board_t *fl_board(void);
#else
static inline const fl_board_t *fl_board(void) {
    static const fl_board_t defaults=FL_BOARD_DEFAULT;
    return &defaults;
}
#endif
#define FL_PIN(name) (fl_board()->gpio[FP_##name])
#define FL_HAS(name) ((fl_board()->enabled & FB_##name) != 0)
#ifdef __cplusplus
}
#endif
