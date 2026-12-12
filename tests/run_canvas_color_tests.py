"""Use the bundled LovyanGFX converter to catch RGB565->RGB888 promotion."""
from pathlib import Path
import os,subprocess,tempfile
r=Path(__file__).resolve().parents[1]
code=r'''
#include <cassert>
#include <cstdint>
#include <cstddef>
#include "lgfx/v1/misc/colortype.hpp"
#define FRESLEST_LCD_MODEL 9341
struct Screen{
 lgfx::color_conv_t converter;uint32_t raw=0;long width(){return 320;}long height(){return 240;}
 template<class C>void fillRect(int,int,int,int,C c){raw=converter.convert(c);}
 template<class C>void fillRoundRect(int,int,int,int,int,C c){raw=converter.convert(c);}
 template<class C>void drawRoundRect(int,int,int,int,int,C c){raw=converter.convert(c);}
 template<class C>void drawRect(int,int,int,int,C c){raw=converter.convert(c);}
 template<class C>void drawLine(int,int,int,int,C c){raw=converter.convert(c);}
 void setCursor(int,int){}void setTextSize(int){}void print(const char*){}
}tft;
struct {int x=0,y=0;}usbPointer;bool usbInputHit(int,int,int,int){return false;}
struct Theme{uint16_t bg=0,panel=1,text=2,dim=3,selbg=4,accent=5;};
Theme th;Theme& TH(){return th;}
#include "ui_canvas.h"
#include "settings_canvas.h"
int main(){
 for(uint16_t c:{uint16_t(0),uint16_t(0xffff),uint16_t(0x07e0),uint16_t(0xf800),uint16_t(0x10a2),uint16_t(0xa514),uint16_t(0x2104),uint16_t(0x07ff)}){
  auto expected=tft.converter.convert(c);
  auto a=uiBox(20,80,100,30),b=settingBox(20,80,100,30);
  assert(a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h);
  fmui::panel(a,c);assert(tft.raw==expected);
  th.panel=th.accent=c;
  fmui::button(b,"",false);assert(tft.raw==expected);
  fmui::button(b,"",true);assert(tft.raw==expected);
  fmui::meter(b,24,100);assert(tft.raw==expected);
  uint16_t colors[8];fmui::palette(colors,0,c);
  assert(tft.converter.convert(colors[7])==expected);
 }
 uint32_t rgb=0x55cc33;tft.fillRect(20,80,100,30,rgb);assert(tft.raw==tft.converter.convert(rgb));
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'colors.cpp';p.write_text(code);exe=p.with_suffix('')
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-g','-fsanitize=address,undefined','-fno-pie','-no-pie','-I'+str(r/'OS/components/LovyanGFX/src'),'-I'+str(r/'OS/freslest/src/freslest'),str(p),str(r/'OS/freslest/src/freslest/fmui_atlas.cpp'),'-lz','-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
print('PASS: real LovyanGFX converter preserves RGB565 in FMUI controls and handles explicit RGB888')
