#include "apps.h"
#include <esp_attr.h>
#include "ui_layout.h"
#include "../../gfx.h"
#include "../../input.h"
#include "settings.h"
#include "fmui_controls.h"
#include "../../usb_input.h"

static constexpr int CW = 40;   // columns
static constexpr int CH = 24;   // rows (fit screen)

static int paintCell(){return uiCompact(tft.width())?6:9;}
static int paintX(){return (tft.width()-CW*paintCell())/2;}
static int paintY(){return uiCompact(tft.width())?54:60;}

static EXT_RAM_BSS_ATTR uint8_t canvas[CH][CW];
static int cx = CW/2;
static int cy = CH/2;

static constexpr uint16_t palette[]={0xFFFF,0x07FF,0xFFE0,0xF81F,0x07E0};
static constexpr uint16_t paper=0x1084;
static unsigned pen=0;
static void swatches(){
  int x=paintX()+CW*paintCell()+7;
  for(int i=0;i<5;++i){
    int y=paintY()+i*25;
    fmui::panel({x,y,22,22},unsigned(i)==pen?TH().accent:TH().panel);
    fmui::panel({x+4,y+4,14,14},palette[i]);
  }
}

static uint32_t okDownAt = 0;
static bool okWasDown = false;

static void drawCell(int x, int y) {
  uint16_t c = canvas[y][x] ? palette[canvas[y][x]-1] : paper;
  tft.fillRect(paintX() + x*paintCell(), paintY() + y*paintCell(), paintCell(), paintCell(), c);
}

static void drawCursor(bool on) {
  int x = paintX() + cx*paintCell();
  int y = paintY() + cy*paintCell();
  if(!on){drawCell(cx,cy);return;}
  uint16_t c=TH().accent;
  tft.drawRect(x, y, paintCell(), paintCell(), c);
}

static void drawPaintFull() {
  drawHeader("Paint");
  drawFooter("OK Draw   Hold OK Color","BACK Menu");
  clearBody();
  fmui::panel({paintX()-4,paintY()-4,CW*paintCell()+8,CH*paintCell()+8},TH().panel);
  tft.fillRect(paintX(),paintY(),CW*paintCell(),CH*paintCell(),paper);
  for(int y=0;y<CH;++y)for(int x=0;x<CW;++x)if(canvas[y][x])drawCell(x,y);
  swatches();
  drawCursor(true);
}

void paintEnter() {
  // keep canvas content in RAM (no auto-clear)
  drawPaintFull();
}

void paintLoop(uint32_t now) {
  bool moved=false;
  for(int i=0;i<5;++i){
    if(usbInputHit(paintX()+CW*paintCell()+7,paintY()+i*25,22,22)){pen=i;swatches();return;}
  }
  const fmui::Rect area{paintX(),paintY(),CW*paintCell(),CH*paintCell()};
  if(usbPointer.visible && usbPointer.left && area.contains(usbPointer.x,usbPointer.y)){
    drawCell(cx,cy);
    cx=(usbPointer.x-area.x)/paintCell();
    cy=(usbPointer.y-area.y)/paintCell();
    canvas[cy][cx]=pen+1;
    drawCell(cx,cy);
    drawCursor(true);
  }

  if (bLeft.pressed())  { drawCursor(false); cx = (cx-1+CW)%CW; moved=true; }
  if (bRight.pressed()) { drawCursor(false); cx = (cx+1)%CW; moved=true; }
  if (bUp.pressed())    { drawCursor(false); cy = (cy-1+CH)%CH; moved=true; }
  if (bDown.pressed())  { drawCursor(false); cy = (cy+1)%CH; moved=true; }

  if (moved) {
    drawCursor(true);
  }

  // detect OK hold for color
  bool okDown = bOk.down();
  if (okDown && !okWasDown) { okDownAt = now; okWasDown = true; }
  if (!okDown && okWasDown) {
    uint32_t held = now - okDownAt;
    okWasDown = false;
    if (held >= 500) {
      pen=(pen+1)%5;
      swatches();
      return;
    } else {
      // short press -> toggle pixel
      canvas[cy][cx]=canvas[cy][cx]==pen+1?0:pen+1;
      drawCell(cx, cy);
      drawCursor(true);
    }
  }
}
