#pragma once
#include "../../OS/freslest/lcd_profile.h"

#include "../../common/board/fl_board.h"
#define LCD_MOSI FL_PIN(MOSI)
#define LCD_SCLK FL_PIN(SCK)
#define LCD_CS FL_PIN(TFT_CS)
#define LCD_DC FL_PIN(DC)
#define LCD_RST FL_PIN(RST)
#define LCD_BL FL_PIN(BL)
#define LCD_BL_ON 1

// 40 MHz default: increase to 60 MHz ONLY if panel/wiring is stable.
#define LCD_SPI_HZ (40 * 1000 * 1000)

// Keep the fast 320x240 Doom render; the LCD driver scales it to 480x320.
// Options > FULL SCREEN switches between scaled fullscreen and centered mode.
#define FRESLEST_FAST_VIDEO 1
#define LCD_X_OFFSET 0
#define LCD_Y_OFFSET 0
#if FRESLEST_LCD_MODEL == 9341
// Match LovyanGFX rotation 3: MV|MY|ML|BGR. MX would mirror glyphs.
#define LCD_MADCTL 0xB8
#else
#define LCD_MADCTL 0xE8
#endif
#define LCD_INVERT FRESLEST_LCD_INVERT

#define BTN_UP FL_PIN(UP)
#define BTN_DOWN FL_PIN(DOWN)
#define BTN_LEFT FL_PIN(LEFT)
#define BTN_RIGHT FL_PIN(RIGHT)
#define BTN_OK FL_PIN(OK)
#define BTN_BACK FL_PIN(BACK)
#define BTN_FIRE FL_PIN(FIRE)

// 0: no automatic map start; open main menu over title screen
#define DOOM_START_IN_LEVEL 0
#define DOOM_START_IN_MENU 1
