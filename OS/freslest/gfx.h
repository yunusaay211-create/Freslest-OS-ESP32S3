#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include "lcd_profile.h"

#include "../../common/board/fl_board.h"
#define PIN_TFT_MOSI FL_PIN(MOSI)
#define PIN_TFT_SCK  FL_PIN(SCK)
#define PIN_TFT_CS   FL_PIN(TFT_CS)
#define PIN_TFT_DC   FL_PIN(DC)
#define PIN_TFT_RST  FL_PIN(RST)
#define PIN_TFT_BL   FL_PIN(BL)
#define PIN_SD_MISO  FL_PIN(MISO)
#define PIN_SD_CS    FL_PIN(SD_CS)

// ===== PERF =====
static constexpr uint32_t SPI_FREQ_WRITE = 27000000; // safer for full-screen line writes
static constexpr uint32_t FRAME_MS = 16;             // ~60fps

// global display
extern lgfx::LGFXBase& tft;

void gfxBegin();
int gfxUiWidth();
int gfxUiHeight();
void gfxSetCompactUi(bool enabled);
void gfxPresent();
void gfxInvalidate();
uint16_t *gfxCaptureClient();
void gfxRestoreClient(uint16_t *saved);
void gfxReleaseClient(uint16_t *saved);
void gfxTrackChanges(bool enabled);
void gfxDamage(int x, int y, int w, int h);
uint32_t gfxPresentationCount();
void gfxMirrorTick();
bool gfxHealthy();
bool frameReady(uint32_t now);


// ===== Backlight (PWM) =====
void backlightInit();
void backlightSet(uint8_t level255);

bool gfxMovie(uint16_t *pixels,int width,int height,const char *hud);
