"""Exercise the actual Desktop shell against a display and input test double."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / "OS/freslest/src/freslest/desktop.cpp").read_text()
apps = (root / "OS/freslest/src/freslest/apps.cpp").read_text()
header = (root / "OS/freslest/src/freslest/apps.h").read_text()
app_ids = header[header.index("enum AppId"):header.index("};") + 2]
chrome = apps[apps.index("static char headerTitle"):apps.index("// ======================= BOOT")]
platform = r'''
#include <algorithm>
#include <cassert>
#define EXT_RAM_BSS_ATTR
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cmath>
#include <string>
#include "fmui_paint.h"
#include "ui_layout.h"
using std::isfinite;
bool darkMode=true;
float temperatureRead(){return 40.0f;}
unsigned frestoreInstalledPage(bool,unsigned off,char names[][35],char ids[][25],unsigned cap){unsigned n=0;while(n<cap && off+n<31){snprintf(names[n],35,"Card %u",off+n);snprintf(ids[n],25,"card-%u",off+n);++n;}return n;}
std::string launched;bool frestoreOpenInstalled(const char* id){launched=id;return true;}
#include <string>
#include <vector>
#include "usb_input.h"
#include "freslest_video.h"
#include "vga_pixels.h"
#include "ui_layout.h"
#include "desktop.h"
struct Button { bool pressedEdge=false; bool pressed(){return pressedEdge;} } bUp,bDown,bLeft,bRight,bOk,bBack,bFire;
''' + app_ids + r'''
UsbPointer usbPointer;
AppId app=APP_MENU;
unsigned loops=0;
bool tab=false;
int model=0;
void enterApp(AppId id){app=id;model=0;}
void systemPowerMenu(){enterApp(APP_SYSTEM_ACTION);}
uint16_t *gfxCaptureClient(){return new uint16_t[480*320]{static_cast<uint16_t>(model)};}
void gfxReleaseClient(uint16_t *p){delete[] p;}
void gfxRestoreClient(uint16_t *p){model=*p;delete[] p;}
void appWindowTransition(AppId next,bool,bool){enterApp(next);}

void backToMenu(){app=APP_MENU;}
void appLoop(uint32_t){
 ++loops;
 if(usbPointer.click)assert(usbPointer.x>=0&&usbPointer.x<480&&usbPointer.y>=0&&usbPointer.y<320);
 if(app==APP_FILES&&bBack.pressed())enterApp(APP_APPS);
}
bool textEntryActive(){return false;}
bool usbInputTasks(){return tab;}
bool usbInputAttached(){return false;}
bool usbInputHit(int,int,int,int){return false;}
void usbInputTextMode(bool){}
int usbInputCharacter(){return -1;}
bool rtcGetLocal(struct tm&){return false;}
struct WiFiType {int status(){return 0;}} WiFi;
constexpr int WL_CONNECTED=3;
struct BleInfo {int connected;};
BleInfo freslestBleInfo(){return {0};}
struct UsbStorage {bool present(){return false;}};
UsbStorage usbStorageInfo(){return {};}
bool soundEnabled=true;
const char *installNoticeText(){return nullptr;}
bool installNoticeUpdate(uint32_t,bool,bool){return false;}
bool nesPlayerFullscreen(){return false;}
unsigned headerStatuses=0;
void systemStatusDraw(bool){++headerStatuses;}
void drawBatteryTopBar(bool){++headerStatuses;}
uint32_t fpsValue=30;
bool footerDirty=true;
struct Theme {int bg=0,panel=1,text=2,accent=3,dim=4,selbg=5;};
Theme TH(){return {};}
struct SerialType{void println(const char*){}} Serial;
freslest_display_t output=FRESLEST_DISPLAY_LCD;
freslest_display_t freslest_video_output(){return output;}
void freslest_video_diagnostics(){}
const char *freslest_hid_status(){return "test";}
struct Version{const char* version="1.5";};
const Version* esp_app_get_description(){static Version v;return &v;}
int constrain(int v,int lo,int hi){return std::clamp(v,lo,hi);}
namespace lgfx {
struct LGFX_Sprite {
  static uint16_t pixels[640*480];
  bool sized=false;
  unsigned appImages=0;
  std::vector<std::string> words;
  void setPsram(bool){}
  void setColorDepth(int){}
  void setTextWrap(bool){}
  void setSwapBytes(bool){}
  void *createSprite(int w,int h){assert((w==640&&h==480)||(w==320&&h==240)||(w==480&&h==320));sized=true;return pixels;}
  void *getBuffer(){return sized?pixels:nullptr;}
  int width(){return sized?640:480;}
  int height(){return sized?480:320;}
  void setTextColor(int,int=0){}
  void setTextSize(int){}
  void setCursor(int,int){}
  void print(const char* s){words.emplace_back(s);}
  void print(unsigned n){words.emplace_back(std::to_string(n));}
  void printf(const char* format,...){
    char text[128];
    va_list args;va_start(args,format);vsnprintf(text,sizeof(text),format,args);va_end(args);
    print(text);
  }
  void fillScreen(int){words.clear();}
  void drawLine(int,int,int,int,int){} void drawRect(int,int,int,int,int){} void drawRoundRect(int,int,int,int,int,int){} void drawCircle(int,int,int,int){}
  void fillCircle(int,int,int,int){}
  void fillTriangle(int,int,int,int,int,int,int){}
  unsigned runs=0;
  int statusColor=-1,taskColor=-1,shadowColor=-1;
  void fillRect(int x,int y,int w,int h,int c){
    ++runs;
    if(x==0 && w==640 && y==0 && h==28)statusColor=c;
    if(x==0 && w==640 && y==446 && h==34)taskColor=c;
  }
  void fillRoundRect(int,int,int,int,int r,int c){if(r==7)shadowColor=c;}
  void pushImage(int x,int y,int w,int h,const uint16_t *p){assert(x>=0&&y>=0&&w<=480&&h<=320&&p);++appImages;}
};
uint16_t LGFX_Sprite::pixels[640*480];
using LGFXBase = LGFX_Sprite;
}
lgfx::LGFX_Sprite tft;
#include "fmui_controls.h"
bool usbInputDoomExportMode(){return false;}
bool desktopHasWindow();
namespace fpm2 { static bool playing; bool active(){return playing;} }
bool desktopVisible();
'''
test = r'''
struct BoundedText {
 fmui::Rect box;
 int ink=0,edge=0;
 void fillRect(int x,int y,int w,int h,int){
   assert(w>0&&h>0&&box.contains(x,y)&&box.contains(x+w-1,y+h-1));
   ++ink;edge=std::max(edge,x+w);
 }
};
void click(int x,int y,uint32_t now,bool hold=false){
 usbPointer={x,y,true,hold,true,false,0};desktopUpdate(now);usbPointer.click=false;
}
int main(int argc,char**argv){
 output=argc>1&&std::string(argv[1])=="vga"?FRESLEST_DISPLAY_VGA:FRESLEST_DISPLAY_LCD;
 desktopBegin();assert(desktopVisible()&&!desktopHasWindow());
 fpm2::playing=true;assert(!desktopVisible());fpm2::playing=false;assert(desktopVisible());
 assert(layout.width==(output==FRESLEST_DISPLAY_VGA?640:FRESLEST_LCD_WIDTH));
 static uint16_t pixels[480*320];
 desktopUpdate(300);assert(desktopCompose(pixels,false));assert(canvas.runs && !strcmp(statusLine,"Offline  Chip 40C  --:--"));
 if(layout.vga()){
   assert(canvas.statusColor==0 && canvas.taskColor==0);
   fl_damage_t none{},screen{};
   statusDirty=true;
   assert(desktopPatch(pixels,none,screen)&&!statusDirty);
   assert(!screen.full&&screen.count==1&&screen.rect[0].top==0&&screen.rect[0].bottom==layout.status());
   screen={};assert(desktopPatch(pixels,none,screen)&&!screen.full&&!screen.count);
 }
 if(!layout.vga())assert(shellBlack()==0x10a3);
 assert(!strcmp(shortcuts[0].name,"Files")&&!strcmp(shortcuts[1].name,"Fres3Party"));
 BoundedText labels{{3,4,47,16}};
 fmui::text(labels,labels.box,"Çalışma penceresi",0xffff,0);
 assert(labels.ink>0 && labels.edge<=50);
 const char *turkish="İı";assert(fmui::readGlyph(turkish)!=fmui::readGlyph(turkish));
 BoundedText tiny{{0,0,2,16}};fmui::text(tiny,tiny.box,"File",0xffff,0);assert(!tiny.ink);
 auto icon=layout.icon(0);click(icon.x+10,icon.y+6,350);assert(app==APP_FILES&&desktopHasWindow());
 assert(desktopCompose(pixels,true));auto client=layout.client(windows[0].box);
 if(layout.vga())assert(canvas.shadowColor==0);
 click(client.x+client.w/2,client.y+client.h/2,370);assert(loops==1);
 if(layout.vga()){
   fl_damage_t damage{},screen{};fl_damage_add(&damage,3,8,9,1);
   assert(desktopPatch(pixels,damage,screen));assert(screen.count==1&&screen.rect[0].left==client.x+3&&screen.rect[0].top==client.y+8);
   drawHeader("Files");drawFooter("Up/Down select","Back");
   assert(desktopCompose(pixels,true));auto body=layout.client(windows[0].box);int head=uiHeaderHeight(tft.width());
   assert(body.h==tft.height()-head);
   damage={};screen={};fl_damage_add(&damage,3,head-3,9,5);assert(desktopPatch(pixels,damage,screen));
   assert(screen.count==1 && screen.rect[0].top==body.y && screen.rect[0].bottom==body.y+2);
   auto r=windows[0].box;
   click(r.x+30,r.y+4,380,true);usbPointer.x=400;desktopUpdate(390);
   int gx,gy,gw,gh;assert(desktopDrag(gx,gy,gw,gh));assert(!dirty);assert(!desktopCompose(pixels,false));
   usbPointer.left=false;desktopUpdate(400);assert(!desktopDrag(gx,gy,gw,gh));assert(dirty);
   assert(windows[0].box.x!=r.x);
 }
 auto front=windows[0];click(front.box.x+front.box.w-31,front.box.y+6,500);
 assert(count==1&&!desktopHasWindow()&&app==APP_FILES);
 click(40,layout.task()+3,550);assert(desktopHasWindow()&&app==APP_FILES);
 model=73;click(8,layout.task()+4,600);assert(!desktopHasWindow());
 auto manager=layout.icon(2);click(manager.x+3,manager.y+5,650);assert(count==2&&app==APP_MANAGER);
 click(40,layout.task()+3,700);assert(app==APP_FILES&&model==73);
 auto r=windows[count-1].box;click(r.x+r.w-5,r.y+5,750);assert(count==1&&app==APP_MANAGER);
 r=windows[0].box;click(r.x+r.w-4,r.y+4,780);assert(!count&&app==APP_MENU);
 select(0);
 for(int i=0;i<Count+25;++i){bRight.pressedEdge=true;desktopUpdate(800+i);bRight.pressedEdge=false;}
 bOk.pressedEdge=true;desktopUpdate(1000);bOk.pressedEdge=false;
 assert(app==APP_FRESTORE_APPS&&launched=="card-25");
 enterApp(APP_NES_PLAYER);assert(!desktopVisible());enterApp(APP_GAME_MENU);assert(desktopVisible());
 assert(desktopCloseModal()&&!count);
 shellTime=0xfffffff0u;open(0);assert(desktopHasWindow());
 assert(desktopCompose(pixels,true));fl_damage_t band{};
 assert(!desktopAnimate(&band));shellTime+=48;
 assert(desktopAnimate(&band)&&!band.full&&band.count==1&&band.rect[0].bottom-band.rect[0].top==2);
 shellTime+=96;assert(desktopAnimate(&band));assert(!desktopAnimate(&band));
 assert(desktopCloseModal());assert(!desktopAnimate(&band));
 for(int i=0;i<100;++i){open(0);assert(desktopHasWindow());assert(desktopCloseModal());}
 assert(slotFor(APP_VIDEO)>=0 && slotFor(APP_VIDEO)<layout.capacity());
 select(0);auto video=layout.icon(slotFor(APP_VIDEO));click(video.x+5,video.y+4,2000);
 assert(app==APP_VIDEO && count==1);
 if(layout.vga()){
    auto &win=windows[0];auto box=win.box;
    for(Rect size:{Rect{0,30,640,220},Rect{0,30,320,400},box}){
      win.box=size;
      Rect src=clientSource(win),dest=clientTarget(win,src),full=layout.client(size);
      assert(dest.w<=full.w&&dest.h<=full.h&&dest.x>=full.x&&dest.y>=full.y);
      assert(abs(dest.w*src.h-dest.h*src.w)<std::max(src.w,src.h));
      assert(desktopCompose(pixels,true));
    }
 }
 minimize();assert(!desktopHasWindow()&&app==APP_MENU);
 open(0);assert(app==APP_FILES&&count==2);assert(desktopOpenApp(APP_VIDEO)&&count==2);
 assert(desktopCloseModal()&&app==APP_FILES);assert(desktopCloseModal()&&!count);
 open(slotFor(APP_MUSIC));minimize();assert(app==APP_MENU);focus(0);assert(app==APP_MUSIC);
 assert(desktopCloseModal()&&!count);
 open(slotFor(APP_NETWORK_UPDATE));assert(app==APP_NETWORK_UPDATE&&!desktopVisible());assert(desktopCloseModal());
 open(Count-1);assert(app==APP_SYSTEM_ACTION&&!desktopVisible()&&!count);

}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "desktop.cpp"
    path.write_text(platform + chrome + src[src.index("namespace {"):] + test)
    exe = path.with_suffix("")
    for width,height in ((320,240),(480,320)):
        subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                        "-fno-pie", "-no-pie", f"-DFRESLEST_LCD_WIDTH={width}", f"-DFRESLEST_LCD_HEIGHT={height}", "-I", root / "OS/freslest",
                        "-I", root / "shared_components/freslest_video/include",
                        "-I", root / "OS/freslest/src/freslest", path, root / "OS/freslest/src/freslest/fmui_atlas.cpp", "-lz", "-o", exe], check=True)
        for display in ("vga","lcd"):
            subprocess.run([exe,display], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
print("PASS: FMUI desktop VGA, both LCD models, client coordinates, installed routes, minimize, focus and close")
