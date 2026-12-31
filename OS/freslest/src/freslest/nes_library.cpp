#include "nes_library.h"
#include "apps.h"
#include "../../gfx.h"
#include "../../input.h"
#include "audio_manager.h"
#include "nes_usb.h"
#include "../../usb_input.h"
#include "ui_canvas.h"

#include <LittleFS.h>
#include <esp_attr.h>
#include <FS.h>
#include "nes_core.h"
#include "nes_pacing.h"
#include "nes_audio.h"
#include "ines_header.h"

namespace {
constexpr const char* NES_DIR = "/games/nes";
constexpr int MAX_NES_ROMS = 32;
constexpr int ROW_H = 38;
constexpr int LIST_Y = 56;
constexpr int VISIBLE_ROWS = 4;

EXT_RAM_BSS_ATTR NesRomInfo roms[MAX_NES_ROMS];
int romCount = 0;
int selected = 0;
int topIndex = 0;
bool scanDone = false;

String cleanRomName(const String& path) {
  String s = path;
  int slash = s.lastIndexOf('/');
  if (slash >= 0) s = s.substring(slash + 1);
  String lower=s;lower.toLowerCase();
  if(lower.endsWith(".nes"))s.remove(s.length()-4);
  s.replace('_', ' ');
  return s;
}

bool isNesFileName(const String& name) {
  String s = name;
  s.toLowerCase();
  return s.endsWith(".nes");
}

bool readINesHeader(const String& path, NesRomInfo& out) {
  File f=LittleFS.open(path,"r");
  if(!f) {out.error="Cannot open ROM";return false;}
  uint8_t h[16];size_t size=f.size(),n=f.read(h,16);f.close();INesInfo info;
  if(!parseINes(h,n,size,info)) {out.error=info.error;return false;}
  out.prgKB=info.prgKB;out.chrKB=info.chrKB;out.mapper=info.mapper;
  if(!nesCoreMapperSupported(out.mapper)) {out.error="Unsupported mapper";return false;}
  out.valid=true;out.error="";return true;
}

void sortRoms() {
  for (int i = 0; i < romCount - 1; ++i) {
    for (int j = i + 1; j < romCount; ++j) {
      String a = roms[i].name; a.toLowerCase();
      String b = roms[j].name; b.toLowerCase();
      if (b.compareTo(a) < 0) {
        NesRomInfo tmp = roms[i];
        roms[i] = roms[j];
        roms[j] = tmp;
      }
    }
  }
}

void ensureSelectionVisible() {
  if (selected < topIndex) topIndex = selected;
  if (selected >= topIndex + VISIBLE_ROWS) topIndex = selected - VISIBLE_ROWS + 1;
  if (topIndex < 0) topIndex = 0;
}

void drawLibraryFull(){
 tft.fillScreen(TH().bg);drawHeader("NES Library");clearBody();drawFooter("U/D Select OK Open","FIRE USB BACK Game");
 fmui::format(uiBox(20,44,440,15),TH().dim,TH().bg,"%d games   L/R Page   USB keyboard supported",romCount);
 if(!romCount){
  fmui::symbol(tft.width()/2-12,uiCanvasY(74),fmui::Games,TH().accent,TH().bg);
  fmui::label(uiBox(20,114,440,28),"No NES games found",TH().text,TH().bg,fmui::Center);
  fmui::mono(uiBox(20,150,440,22),"Choose USB Transfer below to add .nes files.",TH().dim,TH().bg);
  fmui::mono(uiBox(20,174,440,22),"Copy to drive root, EJECT, then return here.",TH().dim,TH().bg);
 }
 for(int row=0;row<VISIBLE_ROWS&&topIndex+row<romCount;++row){
  int i=topIndex+row,y=LIST_Y+row*ROW_H;
  fmui::row(uiBox(20,y+4,440,32),roms[i].name.c_str(),i==selected);
 }
 if(selected<romCount){
  auto r=uiBox(24,211,432,20);
  const auto &rom=roms[selected];
  if(rom.valid)fmui::format(r,TH().dim,TH().bg,"Mapper %u | PRG %u KB | CHR %u KB",rom.mapper,rom.prgKB,rom.chrKB);
  else fmui::mono(r,rom.error.c_str(),TFT_RED,TH().bg);
 }
 fmui::row(uiBox(20,234,440,28),"USB Transfer to PC",selected==romCount);
 fmui::row(uiBox(20,265,440,28),"Fullscreen",selected==romCount+1,nesFullscreen?"ON":"OFF");
}
}

void nesLibraryRefresh() {
  romCount = 0;
  selected = 0;
  topIndex = 0;
  scanDone = true;

  if (!LittleFS.exists("/games")) LittleFS.mkdir("/games");
  if (!LittleFS.exists(NES_DIR)) LittleFS.mkdir(NES_DIR);
  File dir = LittleFS.open(NES_DIR);
  if (!dir || !dir.isDirectory()) return;

  File f = dir.openNextFile();
  while (f && romCount < MAX_NES_ROMS) {
    if (!f.isDirectory()) {
      String path = f.path();
      if (path.length() == 0) path = f.name();
      if(!path.startsWith("/"))path=String(NES_DIR)+"/"+path;
      if(path.startsWith("/littlefs/"))path=path.substring(9);
      if (isNesFileName(path)) {
        NesRomInfo info;
        info.path = path;
        info.name = cleanRomName(path);
        f.close();
        readINesHeader(path, info);
        roms[romCount++] = info;
        f = dir.openNextFile();
        continue;
      }
    }
    f.close();
    f = dir.openNextFile();
  }
  dir.close();
  sortRoms();
}

void nesLibraryEnter() {
  nesLibraryRefresh();
  drawLibraryFull();
}

void nesLibraryLoop(uint32_t now){
 (void)now;if(bFire.pressed()){enterApp(APP_USB_TRANSFER);return;}
 int count=romCount+2;bool changed=false,open=bOk.pressed();
 if(bUp.pressed()){selected=(selected+count-1)%count;changed=true;}
 if(bDown.pressed()){selected=(selected+1)%count;changed=true;}
 if(bLeft.pressed()||bRight.pressed()){selected=constrain(selected+(bRight.pressed()?VISIBLE_ROWS:-VISIBLE_ROWS),0,count-1);changed=true;}
 if(uiCanvasHit(20,LIST_Y,440,VISIBLE_ROWS*ROW_H)){int i=topIndex+(uiCanvasPointerY()-LIST_Y)/ROW_H;if(i<romCount){selected=i;open=true;changed=true;}}
 if(uiCanvasHit(20,234,440,28)){selected=romCount;open=true;}
 if(uiCanvasHit(20,265,440,28)){selected=romCount+1;open=true;}
 if(changed){if(selected<romCount)ensureSelectionVisible();drawLibraryFull();}
 if(open){
  if(selected==romCount){enterApp(APP_USB_TRANSFER);return;}
  if(selected==romCount+1){nesFullscreen=!nesFullscreen;settingsSave();drawLibraryFull();return;}
  if(roms[selected].valid)enterApp(APP_NES_PLAYER);
 }
}

const NesRomInfo* nesSelectedRom() {
  if (romCount <= 0 || selected < 0 || selected >= romCount) return nullptr;
  return &roms[selected];
}

namespace {
bool playing=false;
NesPacing pace;
uint32_t started, emulated, draws, presentedAtStart, coreUs, loadUs;
void drawControlsHelp() {
  fmui::row({6,74,94,24},"UP+OK",false);
  fmui::label({12,100,82,18},"START",TH().dim,TH().bg);
  fmui::row({6,126,94,24},"DOWN+OK",false);
  fmui::label({12,152,82,18},"SELECT",TH().dim,TH().bg);
}

}
bool nesPlayerFullscreen() {return playing&&nesFullscreen;}
void nesPlayerExit() {
  if(!playing)return;
  const auto stats=nesAudioStats();
  Serial.printf("NES ms=%u load_us=%u ticks=%u draws=%u presents=%u core_us=%u lost=%u sound=%d underruns=%u drops=%u\n",
      unsigned(millis()-started),unsigned(loadUs),unsigned(emulated),unsigned(draws),
      unsigned(gfxPresentationCount()-presentedAtStart),unsigned(coreUs),unsigned(pace.lost),
      stats.running,unsigned(stats.underruns),unsigned(stats.dropped));
  nesCoreStop();playing=false;
}
void nesPlayerEnter() {
  nesPlayerExit();
  tft.fillScreen(0);
  if(!nesFullscreen) {drawHeader("NES Player");drawFooter("OK=A FIRE=B","BACK Library");clearBody();}
  nesCoreSetFullscreen(nesFullscreen);
  const NesRomInfo* rom=nesSelectedRom();
  String filename=rom?String("/littlefs")+rom->path:String("");
  loadUs=micros();
  if(!rom||!rom->valid||!nesCoreStart(filename.c_str())) {
    drawHeader("NES Player");drawFooter("OK Retry","BACK Library");clearBody();
    fmui::row(uiBox(20,114,440,34),"ROM failed to start",true);
    fmui::label(uiBox(30,155,420,20),"Check LittleFS, PSRAM and the ROM file.",TH().text,TH().bg);return;
  }
  loadUs=micros()-loadUs;
  inputNesBegin();audioGame();playing=true;
  if(!nesFullscreen)drawControlsHelp();
  emulated=draws=coreUs=0;presentedAtStart=gfxPresentationCount();
  started=millis();pace.reset(micros());
}
void nesPlayerLoop(uint32_t now) {
  if(!playing) {if(bOk.pressed())nesPlayerEnter();return;}
  const uint32_t us=micros();
  unsigned frames=pace.due(us);
  if(!frames)return;
  for(unsigned i=0;i<frames;i++)nesCoreFrame(i+1==frames,inputNesPad());
  coreUs+=micros()-us;emulated+=frames;++draws;
  (void)now;
}
