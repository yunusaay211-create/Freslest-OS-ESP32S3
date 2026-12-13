#include "apps.h"
#include "ui_layout.h"
#include "../../gfx.h"
#include "../../input.h"
#include "system_status.h"
#include "settings.h"
#include "fmui_controls.h"
#include <WiFi.h>
#include "../../usb_input.h"
static uint32_t lastDraw=0;
static bool editing=false;
static int field=0,values[6]={2026,1,1,0,0,0};
static const char* labels[]={"Year","Month","Day","Hour","Minute","Second"};
static const int lo[]={2024,1,1,0,0,0},hi[]={2099,12,31,23,59,59};
static bool clockCompact(){return uiCompact(tft.width());}
static int clockFieldX(int i){return clockCompact()?10+(i%3)*103:12+(i%3)*156;}
static int clockFieldY(int i){return clockCompact()?88+(i/3)*49:100+(i/3)*64;}
static int clockFieldW(){return clockCompact()?95:148;}
static int clockFieldH(){return clockCompact()?43:56;}
static void drawClock() {
  bool compact=clockCompact();
  tft.fillScreen(TH().bg);drawHeader("Clock");clearBody();
  drawFooter(editing?"L/R Field U/D Value":"OK Set Clock",editing?"OK Save BACK Cancel":"UP NTP  BACK Apps");
  struct tm t;bool valid=rtcGetLocal(t);
  int w=tft.width();
  char text[40];
  if(valid) strftime(text,sizeof(text),"%H:%M:%S",&t);
  else strcpy(text,"Clock not set");
  int y=compact?42:52;
  fmui::panel({10,y,w-20,40},TH().panel);
  fmui::readout({18,y,w/2-8,40},text,TH().text,TH().panel);
  if(valid){
    strftime(text,sizeof(text),"%d.%m.%Y",&t);
    fmui::label({w/2,y,w/2-18,40},text,TH().accent,TH().panel,fmui::Center);
  }
  if(editing) {
    for(int i=0;i<6;i++) {
      int x=clockFieldX(i),fy=clockFieldY(i),fw=clockFieldW(),fh=clockFieldH();
      uint16_t bg=i==field?TH().selbg:TH().panel;
      fmui::panel({x,fy,fw,fh},bg);
      fmui::label({x,fy+1,fw,16},labels[i],i==field?TH().accent:TH().dim,bg,fmui::Center);
      snprintf(text,sizeof(text),i?"%02d":"%04d",values[i]);
      fmui::readout({x,fy+17,fw,fh-17},text,TH().text,bg);
    }
    fmui::button({compact?12:24,compact?193:254,160,compact?18:24},"OK   Save",true);
  } else {
    const char *lines[]={"ESP32-S3 internal RTC   /   UTC+3","NTP sets the clock when Wi-Fi connects.","Set the clock again after power loss."};
    for(int i=0;i<3;++i)
      fmui::label({12,(compact?90:109)+i*(compact?23:28),w-24,21},lines[i],i?TH().dim:TH().text,TH().bg,fmui::Center);
    fmui::button({compact?12:28,compact?176:206,compact?296:300,compact?19:23},"OK   Set date and time",true);
    fmui::button({compact?12:28,compact?197:232,compact?296:300,compact?19:23},"UP   Refresh NTP");
  }
}
void clockEnter() {editing=false;lastDraw=millis();drawClock();}
bool clockCancelEdit() {if(!editing)return false;editing=false;drawClock();return true;}
static void beginEdit() {
  struct tm t;
  if(rtcGetLocal(t)) {values[0]=t.tm_year+1900;values[1]=t.tm_mon+1;values[2]=t.tm_mday;values[3]=t.tm_hour;values[4]=t.tm_min;values[5]=t.tm_sec;}
  editing=true;field=0;drawClock();
}
void clockLoop(uint32_t now) {
  bool compact=clockCompact();
  if(!editing) {
    if(usbInputHit(compact?12:28,compact?176:206,compact?296:300,compact?19:23))bOk.pressedEdge=true;
    if(usbInputHit(compact?12:28,compact?197:232,compact?296:300,compact?19:23))bUp.pressedEdge=true;
    if(bOk.pressed()) {beginEdit();return;}
    if(bUp.pressed())rtcSyncRequest();
    if(now-lastDraw>=1000) {lastDraw=now;drawClock();}
    return;
  }
  bool redraw=false,save=bOk.pressed();int delta=0;
  for(int i=0;i<6;i++)if(usbInputHit(clockFieldX(i),clockFieldY(i),clockFieldW(),clockFieldH())){field=i;redraw=true;}
  if(usbInputHit(compact?12:24,compact?193:254,160,compact?18:24))save=true;
  if(bLeft.pressed()) {field=(field+5)%6;redraw=true;} if(bRight.pressed()) {field=(field+1)%6;redraw=true;}
  if(bUp.pressed())delta=1;
  if(bDown.pressed())delta=-1;
  if(delta) {values[field]+=delta;
  if(values[field]>hi[field])values[field]=lo[field];
  if(values[field]<lo[field]) {values[field]=hi[field];}
    redraw=true;
  }
  if(save) {
    if(rtcSetLocal(values[0],values[1],values[2],values[3],values[4],values[5])) {editing=false;drawClock();return;}
    fmui::label({compact?178:198,compact?193:254,tft.width()-(compact?184:210),compact?18:24},"Invalid date",TFT_RED,TH().bg);return;
  }
  if(redraw)drawClock();
}
