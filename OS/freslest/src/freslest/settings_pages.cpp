#include "fmui_paint.h"
#include "apps.h"
#include "system_actions.h"
#include "desktop.h"
#include "ui_layout.h"
#include "../../gfx.h"
#include "../../input.h"
#include "settings.h"
#include "../../usb_input.h"
#include "audio_manager.h"
#include <freslest_video.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_wifi.h>

#include "ble_advertising.h"

// Compact settings adapter: shared with Wi-Fi pages.
#include "settings_canvas.h"

// ===== Settings menu =====
static const char* SET_ITEMS[] = { "Brightness", "Theme", "WiFi", "Bluetooth", "Sound", "Flash Reset", "Display", "Language" };
static constexpr int SET_COUNT = sizeof(SET_ITEMS)/sizeof(SET_ITEMS[0]);
static int setIndex = 0;

static int tileX(int){return 10;}
static int tileY(int i){return uiHeaderHeight(tft.width())+4+i*((tft.height()-uiHeaderHeight(tft.width())-30)/SET_COUNT);}
static int tileH(){return (tft.height()-uiHeaderHeight(tft.width())-30)/SET_COUNT-2;}
static void drawSettingsRow(int i,bool selected){
 if(desktopHasWindow()){
  int x=tileX(i),y=tileY(i),h=tileH();
  const char *value=i==1?(darkMode?"Dark":"Light"):i==2?(wifiEnabled?"On":"Off"):i==3?(btEnabled?"On":"Off"):i==4?(soundEnabled?"On":"Off"):i==6?(freslest_video_output()==FRESLEST_DISPLAY_VGA?"VGA":"Internal"):i==7?(systemTurkish()?"Türkçe":"English"):"Open";
  using Icon=fmui::RowIcon;
  static constexpr Icon icons[]={Icon::Brightness,Icon::Theme,Icon::Wifi,Icon::Bluetooth,
                                  Icon::Sound,Icon::Reset,Icon::Display,Icon::Browser};
  static_assert(sizeof(icons)/sizeof(*icons)==SET_COUNT);
  fmui::row({x,y,tft.width()-2*x,h},uiLabel(SET_ITEMS[i]),selected,uiLabel(value),icons[i]);
  return;
 }
 int w=tft.width(),row=uiSettingsRow(w),x=uiMenuLeft(w),y=uiMenuTop(w)+i*row;
 fmui::row({x,y,w-2*x,row-2},uiLabel(SET_ITEMS[i]),selected);
}

void drawSettingsMenuFull() {
  tft.fillScreen(TH().bg);
  drawHeader(desktopHasWindow()?"System Settings":"Settings");
  drawFooter("UP/DOWN Move  OK Enter", "BACK Menu");
  clearBody();
  for (int i=0;i<SET_COUNT;i++) drawSettingsRow(i, i==setIndex);
}

void drawSettingsMenuSelectionOnly(int oldIdx, int newIdx) {
  drawSettingsRow(oldIdx, false);
  drawSettingsRow(newIdx, true);
  drawFooter("UP/DOWN Move  OK Enter", "BACK Menu");
}

int __settingsMenuHit() {
  if (desktopHasWindow()) {
    for (int i=0; i<SET_COUNT; ++i)
      if (usbInputHit(tileX(i),tileY(i),tft.width()-2*tileX(i),tileH())) return i;
    return -1;
  }
  const int width=tft.width(),top=uiMenuTop(width),row=uiSettingsRow(width),x=uiMenuLeft(width);
  return usbInputHit(x,top,width-2*x,SET_COUNT*row)?(usbPointer.y-top)/row:-1;
}

// ===== Brightness =====
static void drawBrightnessBar();
void setBrightnessEnter() {
  tft.fillScreen(TH().bg);
  drawHeader("Settings: Brightness");
  drawFooter("L/R Adjust", "BACK Save+Menu");
  clearBody();

  settingHint(68,uiLabel(freslest_video_output()==FRESLEST_DISPLAY_VGA?"LCD backlight only. VGA uses Freslest Desktop.":"Real backlight PWM (BL via MOSFET)."));
  drawBrightnessBar();
}

static void drawBrightnessBar() {
  char value[20]; snprintf(value,sizeof(value),"%d / 255",brightnessUI);
  fmui::meter(settingBox(40,120,400,30),brightnessUI,255);
  fmui::row(settingBox(40,168,400,44),uiLabel("Brightness"),false,value);
}

void setBrightnessLoop(uint32_t now) {
  (void)now;
  bool redraw=false;
  if(settingHit(40,120,400,30)){brightnessUI=constrain((settingPointerX()-40)*255/399,0,255);redraw=true;}
  if (bLeft.pressed())  { brightnessUI = max(0, brightnessUI - 8); redraw=true; }
  if (bRight.pressed()) { brightnessUI = min(255, brightnessUI + 8); redraw=true; }
  if (redraw) {
    backlightSet((uint8_t)brightnessUI);
    setBrightnessEnter();
    drawBrightnessBar();
    if (soundEnabled) audioClick();
  }
}

// ===== Theme =====
void setThemeEnter() {
  tft.fillScreen(TH().bg);
  drawHeader("Settings: Theme");
  drawFooter("OK Toggle", "BACK Save+Menu");
  clearBody();

  fmui::row(settingBox(40,100,360,70),uiLabel("Theme"),true,uiLabel(darkMode?"Dark":"Light"));
  settingHint(190,uiLabel("OK changes theme instantly."));
}

void setThemeLoop(uint32_t now) {
  (void)now;
  if(settingHit(40,100,360,70))bOk.pressedEdge=true;
  if (bOk.pressed()) {
    darkMode = !darkMode;
    settingsSave();
    setThemeEnter();
  }
}

// Wi-Fi setup and its persistent station service are in wifi_manager.cpp.

// ===== Bluetooth =====
static void bleStart(){freslestBleStart();}
static void bleStop(){freslestBleStop();}
static int btRow=0;
static uint32_t btRevision=~0u;
static bool btForgetConfirm=false;
static void drawBtScreen(){
  auto s=freslestBleInfo();btRevision=s.revision;
  if(btRow>s.count)btRow=s.count;
  tft.fillScreen(TH().bg);drawHeader("Settings: Bluetooth");clearBody();
  drawFooter("UP/DOWN Select  OK Pair", "BACK Save+Menu");
  char info[80];
  snprintf(info,sizeof(info),"BLE %s    Connected %u    L/R Off/On",btEnabled?"ON":"OFF",s.connected);
  fmui::label(settingBox(20,46,440,23),info,TH().text,TH().bg);
  settingHint(70,uiLabel("Saved devices reconnect. FIRE: scan."));
  if(s.pairMode){
    settingHint(108,uiLabel(s.pairMode==2?"Confirm the same code on both devices:":"Type this code on the Bluetooth keyboard:"));
    snprintf(info,sizeof(info),"%06lu",(unsigned long)s.passkey);
    auto field=settingBox(60,137,360,54);
    fmui::panel(field,TH().panel);
    fmui::readout(field,info,TH().accent,TH().panel);
    settingHint(205,uiLabel(s.pairMode==2?"OK Confirm    BACK Cancel":"Then press ENTER on that keyboard."));return;
  }
  if(btForgetConfirm){
    settingHint(130,uiLabel("Disconnect BLE devices and forget all bonds?"));
    settingHint(164,uiLabel("OK Forget    LEFT Cancel"));return;
  }
  for(unsigned i=0;i<=s.count;i++){
    auto r=settingBox(18,91+i*23,444,21);
    if(i==s.count)fmui::row(r,uiLabel("Forget all paired devices..."),int(i)==btRow);
    else {
      const auto &device=s.devices[i];
      fmui::row(r,device.name,int(i)==btRow,device.connected?"Connected":device.remembered?"Saved":nullptr);
    }
  }
  settingHint(257,s.status[0]?s.status:uiLabel("Turn Bluetooth ON to find a keyboard or mouse."));
  settingHint(277,"BLE: OS/NES. Doom: USB/buttons.");
}
void setBtEnter(){
  btRow=0;btForgetConfirm=false;
  if(btEnabled){bleStart();freslestBleScan();}else bleStop();drawBtScreen();
}
void setBtLoop(uint32_t now){
  (void)now;auto s=freslestBleInfo();bool redraw=false;
  if(s.pairMode){if(bOk.pressed()&&s.pairMode==2)freslestBlePairReply(true);}
  else if(btForgetConfirm){
    if(bOk.pressed()){freslestBleForget();btForgetConfirm=false;redraw=true;}
    if(bLeft.pressed()){btForgetConfirm=false;redraw=true;}
  }else{
    if(bLeft.pressed()||bRight.pressed()){
      btEnabled=bRight.pressed();settingsSave();if(btEnabled)bleStart();else bleStop();redraw=true;
    }
    if(bFire.pressed())freslestBleScan();
    if(bUp.pressed()){btRow=(btRow+s.count)%(s.count+1);redraw=true;}
    if(bDown.pressed()){btRow=(btRow+1)%(s.count+1);redraw=true;}
    bool open=bOk.pressed();
    if(settingHit(18,91,444,(s.count+1)*23)){btRow=(settingPointerY()-91)/23;open=true;redraw=true;}
    if(open){if(btRow==(int)s.count)btForgetConfirm=true;else freslestBleConnect(btRow);redraw=true;}
  }
  if(redraw||s.revision!=btRevision)drawBtScreen();
}

// ===== Entry points for main settings menu =====
AppId settingsMenuToApp(int idx) {
  switch(idx){
    case 0: return APP_SET_BRIGHTNESS;
    case 1: return APP_SET_THEME;
    case 2: return APP_SET_WIFI;
    case 3: return APP_SET_BT;
    case 4: return APP_SET_SOUND;
    case 5: return APP_SET_FLASHRESET;
    case 6: return APP_SET_DISPLAY;
    case 7: return APP_SYSTEM_ACTION;
  }
  return APP_SETTINGS;
}

// allow apps.cpp to use setIndex
int& __settingsIndex() { return setIndex; }
int  __settingsCount() { return SET_COUNT; }


// ===== Sound =====
static void drawSoundDiagnostics() {
  auto area=settingBox(18,222,444,66);
  fmui::panel(area,TH().panel);
  if(!FL_HAS(DF)){fmui::mono(area,"DFPlayer disabled in Installer",TH().text,TH().panel);return;}
  AudioDiagnostics d=audioGetDiagnostics();
  char line[88];
  snprintf(line,sizeof(line),"UART1 TX%d RX%d 9600 | TX:%lu RX:%lu",FL_PIN(TX),FL_PIN(RX),(unsigned long)d.txPackets,(unsigned long)d.rxPackets);
  fmui::mono(settingBox(28,225,424,18),line,TH().dim,TH().panel);
  if(!d.ready)snprintf(line,sizeof(line),"%s",uiLabel("Initializing DFPlayer / SD card..."));
  else if(d.replySeen)snprintf(line,sizeof(line),"Module replied | SD:%s | files:%u",d.cardKnown?(d.cardPresent?"OK":"absent"):"unknown",d.fileCount);
  else strcpy(line,"No RX reply yet; check TX/GND and playback.");
  fmui::mono(settingBox(28,245,424,18),line,TH().text,TH().panel);
  snprintf(line,sizeof(line),"Last MP3:%04u | error:%u | TX failures:%lu",d.lastTrack,d.lastError,(unsigned long)d.txFailures);
  fmui::mono(settingBox(28,265,424,18),line,TH().dim,TH().panel);
}

void setSoundEnter() {
  tft.fillScreen(TH().bg);
  drawHeader("Settings: Sound");
  drawFooter("L/R Volume  OK Mute", "BACK Save+Menu");
  clearBody();
  fmui::row(settingBox(30,72,420,32),uiLabel("Sound"),soundEnabled,uiLabel(soundEnabled?"ON":"OFF"));
  fmui::meter(settingBox(40,140,400,26),soundVolume,255);
  char volume[32];snprintf(volume,sizeof(volume),"Volume   %d / 255",soundVolume);
  fmui::label(settingBox(40,169,400,23),volume,TH().text,TH().bg);
  settingHint(199,uiLabel("UP: Test MP3 | DOWN: UART diagnostics"));
  drawSoundDiagnostics();
}

void setSoundLoop(uint32_t now) {
  static uint32_t lastStatus=0;
  if(bUp.pressed())audioTest();
  if(bDown.pressed())audioPrintDiagnostics();
  bool redraw = false;
  if(settingHit(30,72,420,32))bOk.pressedEdge=true;
  if(settingHit(40,140,400,26)){soundVolume=constrain((settingPointerX()-40)*255/399,0,255);redraw=true;}
  if(settingHit(40,194,400,22))bUp.pressedEdge=true;
  if (bLeft.pressed())  { soundVolume = max(0, soundVolume - 10); redraw = true; }
  if (bRight.pressed()) { soundVolume = min(255, soundVolume + 10); redraw = true; }
  if (bOk.pressed())    { soundEnabled = !soundEnabled; redraw = true; }

  if (redraw) {
    settingsSave();
    // apply immediately
    soundApply();
    setSoundEnter();
    // small feedback only if turning ON or adjusting volume (avoid sound when muted)
    if (soundEnabled) audioClick();
  }
  if(now-lastStatus>=500) {lastStatus=now;drawSoundDiagnostics();}
}




void setBtExit() {
  // keep BLE state according to btEnabled; stopping saves power when leaving page.
  freslestBlePairReply(false);
  if (!btEnabled) bleStop();
}

// ===== Display output =====
static int displayChoice=0;
#include <vga_tuning.h>
static constexpr int DisplayRows=6, DisplayStep=25;
void setDisplayEnter();
static bool tuning=false,testing=false,tuneError=false;
static int tuneRow;
static uint32_t draft,until;
static void drawTune(){
 const char *modes[]={"Auto","RGB332","RGB221","RGB111"};
 const char *labels[]={"VGA RGB","Red","Green","Blue","VGA MHz","Reset VGA colors and clock"};
 tft.fillScreen(TH().bg);drawHeader("Settings: Display");clearBody();
 drawFooter("UP/DOWN Select  OK Apply","BACK Cancel");
 for(int i=0;i<6;++i){
  char text[24]={};
  if(i==0)snprintf(text,sizeof(text),"%s",modes[draft&15]);
  else if(i<=3)snprintf(text,sizeof(text),"%u%%",vga_part(draft,i)*10);
  else if(i==4)snprintf(text,sizeof(text),"%u.%03u MHz",vga_clock(draft)/1000000,vga_clock(draft)%1000000/1000);
  fmui::row(settingBox(20,58+i*DisplayStep,440,DisplayStep-2),uiLabel(labels[i]),i==tuneRow,text);
 }
 settingHint(214,uiLabel(tuneError?"VGA preview failed":testing?"OK saves. Auto revert in 12 s.":"LEFT / RIGHT to change. OK to test."));
 fmui::button(settingBox(20,236,440,34),uiLabel(testing?"Keep settings":"Test VGA"),testing);
}
void setDisplayExit(){
 if(testing){freslest_vga_apply(freslest_vga_settings(),false);gfxInvalidate();}
 testing=tuning=false;
}
static void tuneLoop(uint32_t now){
 const bool ok=bOk.pressed()||settingHit(20,236,440,34);
 if(testing){
  if(int32_t(now-until)>=0 || ok){
   bool keep=int32_t(now-until)<0 && ok;
   tuneError=keep && !freslest_vga_apply(draft,true);
   if(!keep || tuneError)freslest_vga_apply(freslest_vga_settings(),false);
   testing=false;gfxInvalidate();
   if(keep&&!tuneError){tuning=false;setDisplayEnter();return;}
   drawTune();
  }
  return;
 }
 int step=bLeft.pressed()?-1:bRight.pressed()?1:0;
 if(settingHit(20,58,440,6*DisplayStep)){
  tuneRow=(settingPointerY()-58)/DisplayStep;
  if(tuneRow<0||tuneRow>5){tuneRow=0;return;}
  step=settingPointerX()<135?-1:settingPointerX()>=305?1:0;
 }else if(bUp.pressed()||bDown.pressed())tuneRow=(tuneRow+(bUp.pressed()?5:1))%6;
 else if(!step&&!ok)return;
 tuneError=false;
 if(tuneRow==5&&(step||ok)){draft=VGA_DEFAULT;tuneRow=0;}
 else if(step){
  unsigned shift=tuneRow*4;int value=vga_part(draft,tuneRow)+step;
  if(tuneRow==0||tuneRow==4)value=(value+4)%4;
  else value=value<5?5:value>15?15:value;
  draft=(draft&~(15u<<shift))|(unsigned(value)<<shift);
 }else if(ok){
  testing=freslest_vga_apply(draft,false);tuneError=!testing;
  until=now+12000;gfxInvalidate();
 }
 drawTune();
}
static bool displayConfirm=false,displaySaveError=false,displayProfileHint=false;
#if FRESLEST_LCD_MODEL == 9341
static constexpr int loadedLcd=1;
#else
static constexpr int loadedLcd=0;
#endif
static void drawDisplayPage(){
 tft.fillScreen(TH().bg);drawHeader("Settings: Display");clearBody();
 drawFooter(displayConfirm?"OK Restart + apply":"UP/DOWN Select  OK Apply",freslest_video_output()==FRESLEST_DISPLAY_VGA?"FIRE Raw color test | BACK Cancel":"BACK Cancel");
 char fitLabel[32];snprintf(fitLabel,sizeof(fitLabel),uiLabel("VGA size: %u%%"),freslest_video_fit());
 const char* names[]={"ILI9488 LCD (480x320)","ILI9341 LCD (320x240)",
  "VGA (640x480)",usbInputViewerMode()?"USB PC Viewer: ON":"USB PC Viewer: OFF",fitLabel,"VGA RGB / MHz"};
 for(int i=0;i<DisplayRows;i++)
   fmui::row(settingBox(20,58+i*DisplayStep,440,DisplayStep-2),uiLabel(names[i]),i==displayChoice,i==loadedLcd?uiLabel(" [loaded]"):nullptr);
 if(displayProfileHint)settingHint(216,"Use Installer to enable this display.");
 else settingHint(216,uiLabel(displayChoice==4?"LEFT/RIGHT: VGA size 80-100%":"BACK+RESET: loaded LCD | OK apply"));
 fmui::button(settingBox(20,236,440,34),uiLabel(displayProfileHint?"Install matching OS + Doom profile.":displayConfirm?"Save selection? OK confirms.":"OK Apply / Open selected display settings"),displayConfirm);
 if(displaySaveError)settingHint(276,"Save failed. Output has not changed.");
}
void setDisplayEnter(){setDisplayExit();displayChoice=freslest_video_output()==FRESLEST_DISPLAY_VGA?2:loadedLcd;displayConfirm=false;displaySaveError=false;displayProfileHint=false;drawDisplayPage();}
static void changeVgaFit(int step){
 int fit=(int)freslest_video_fit()+step;
 if(fit<80)fit=100;
 if(fit>100)fit=80;
 displayConfirm=false;displaySaveError=!freslest_video_save_fit((unsigned)fit);
 if(!displaySaveError)gfxInvalidate();
 drawDisplayPage();
}
void setDisplayLoop(uint32_t now){
 if(tuning){tuneLoop(now);return;}
 if(freslest_video_output()==FRESLEST_DISPLAY_VGA&&bFire.pressed()){
  freslest_video_color_test();gfxInvalidate();drawDisplayPage();return;
 }
 if(settingHit(20,58,440,DisplayRows*DisplayStep)){
  int row=(settingPointerY()-58)/DisplayStep;
  if(row<0 || row>=DisplayRows)return;
  displayChoice=row;
  displayConfirm=false;displaySaveError=false;displayProfileHint=false;
  drawDisplayPage();return;
 }
 if(displayChoice==4&&(bLeft.pressed()||bRight.pressed())){changeVgaFit(bLeft.pressed()?-5:5);return;}
 if(bUp.pressed()||bDown.pressed()||bLeft.pressed()||bRight.pressed()){
  int step=(bUp.pressed()||bLeft.pressed())?-1:1;
  displayChoice=(displayChoice+step+DisplayRows)%DisplayRows;displayConfirm=false;displaySaveError=false;displayProfileHint=false;drawDisplayPage();return;
 }
 if(settingHit(20,236,440,34))bOk.pressedEdge=true;
 if(!bOk.pressed())return;
 if(displayChoice==4){changeVgaFit(5);return;}
 if(displayChoice==5){
  if(freslest_video_output()!=FRESLEST_DISPLAY_VGA){settingHint(216,uiLabel("Switch to VGA first."));return;}
  tuning=true;tuneError=false;tuneRow=0;draft=freslest_vga_settings();drawTune();return;
 }
 if((displayChoice<2&&(displayChoice!=loadedLcd||!FL_HAS(LCD)))||(displayChoice==2&&!FL_HAS(VGA))){displayProfileHint=true;displayConfirm=false;drawDisplayPage();return;}
 freslest_display_t selected=displayChoice==2?FRESLEST_DISPLAY_VGA:FRESLEST_DISPLAY_LCD;
 if(displayChoice<3&&selected==freslest_video_output()){enterApp(APP_SETTINGS);return;}
 if(!displayConfirm){displayConfirm=true;drawDisplayPage();return;}
 if(displayChoice==3){if(!usbInputSwitchViewer(!usbInputViewerMode())){displaySaveError=true;drawDisplayPage();}return;}
 if(!freslest_video_save_output(selected)){displaySaveError=true;drawDisplayPage();return;}
 audioStop();tft.fillScreen(0);drawHeader("Restarting display...");gfxPresent();delay(300);ESP.restart();
}

