from pathlib import Path
import os,subprocess
base=Path(__file__).resolve().parent;build=base/'host_build';build.mkdir(exist_ok=True)
s=(base.parent/'freslest/gfx.cpp').read_text();start=s.index('void gfxPresent()');brace=s.index('{',start);end=brace+1;depth=1
while depth:depth+=(s[end]=='{')-(s[end]=='}');end+=1
pre=r'''
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <vector>
#include "freslest_cursor.h"
#include "freslest_video.h"
#include "vga_pixels.h"
void gfxMirrorTick(){}
static unsigned presentationCount=0;

static bool tracked=false;
static fl_damage_t damage{},pendingScreen{};
bool desktopAnimate(fl_damage_t*){return false;}
bool presentTracked(const uint16_t*){return false;}
static bool desktop=false,statusDirty=false,busy=false;static uint16_t deskPixels[VGA_WIDTH*VGA_HEIGHT];
bool desktopVisible(){return desktop;}bool desktopHasWindow(){return desktop;}
bool freslest_video_drag(const uint16_t*,int,int,int,int,int,int){assert(false);return false;}
bool desktopDrag(int&,int&,int&,int&){return false;}
bool desktopPatch(const uint16_t*,const fl_damage_t &client,fl_damage_t &screen){
 screen=client;
 if(statusDirty){fl_damage_add(&screen,0,0,640,28);statusDirty=false;}
 return true;
}
bool desktopCompose(const uint16_t*,bool changed){return changed;}
const uint16_t *desktopPixels(){return deskPixels;}
static bool composite;static unsigned compositePresents;
static fl_damage_t lastDelta;
bool freslest_video_regions(const uint16_t *src,int w,int h,const fl_damage_t *delta,bool,int,int){
 assert(src && w==(desktop?640:480) && h==(desktop?480:320));
 if(busy)return false;
 lastDelta=*delta;
 ++compositePresents;return true;
}
int desktopWidth(){return composite?640:480;}
int desktopHeight(){return composite?480:320;}
constexpr unsigned MALLOC_CAP_SPIRAM=1, MALLOC_CAP_8BIT=2;
void *heap_caps_malloc(size_t bytes,unsigned){return std::malloc(bytes);}
void heap_caps_free(void *p){std::free(p);}
freslest_display_t freslest_video_output(){return composite?FRESLEST_DISPLAY_VGA:FRESLEST_DISPLAY_LCD;}
bool freslest_video_rgb565(const uint16_t* p,int w,int h,bool swapped,bool cursor,int x,int y){assert(p&&w==480&&h==320);(void)swapped;(void)cursor;(void)x;(void)y;compositePresents++;return true;}
struct Pointer{int x=240,y=160;bool visible=false;}usbPointer;
static uint16_t buffer[480*320],shadow[480*320],lcd[480*320];static uint16_t* presented=shadow;
static bool firstPresent=true,oldPointer=false,oldDesktop=false;static int oldX=0,oldY=0;
struct Device{
 void fillRect(int x,int y,int w,int h,unsigned c){for(int yy=std::max(y,0);yy<std::min(y+h,320);yy++)for(int xx=std::max(x,0);xx<std::min(x+w,480);xx++)lcd[yy*480+xx]=c;}
 void pushImage(int x,int y,int w,int h,const uint16_t *pixels){assert(x==0&&w==480&&pixels==buffer+y*w);pending.push_back({y,h});rows+=h;}
 std::vector<std::pair<int,int>> pending;
 int top=0,height=320;unsigned rows=0;void startWrite(){}void endWrite(){assert(pending.empty());}
 void waitDMA(){for(auto [y,h]:pending){
  if(usbPointer.visible&&usbPointer.y>=y&&usbPointer.y<y+h)assert(buffer[usbPointer.y*480+usbPointer.x]==0);
  memcpy(lcd+y*480,buffer+y*480,h*960);
 }pending.clear();}
 void setClipRect(int,int y,int,int h){top=y;height=h;}void clearClipRect(){top=0;height=320;}
 void fillTriangle(int x,int y,int,int,int,int,unsigned c){for(int yy=std::max(y,0);yy<std::min(y+12,320);yy++)for(int xx=std::max(x,0);xx<std::min(x+6,480);xx++)lcd[yy*480+xx]=c;}
}_tft;
int displayWidth=480, displayHeight=320;
void gfxDamage(int x,int y,int w,int h){assert(x==0&&y==0&&w==displayWidth&&h==displayHeight);}
struct Frame{int width(){return displayWidth;}int height(){return displayHeight;}void* getBuffer(){return buffer;}void pushSprite(Device* d,int,int){d->pending.push_back({d->top,d->height});d->rows+=d->height;}}frame;
'''
test=r'''
int main(){
 static uint16_t view[240*135];
 for(int i=0;i<240*135;i++)view[i]=i+1;
 for(int width:{320,480}){
  displayWidth=width;displayHeight=width==320?240:320;
  memset(buffer,0,sizeof(buffer));gfxGameFrame(view);
  int height=width*9/16,top=(displayHeight-height)/2;
  for(int y=0;y<displayHeight;y++)for(int x=0;x<width;x++){
   int j=y-top;
   uint16_t expected=(j<0||j>=height)?0:view[(j*135/height)*240+x*240/width];
   assert(buffer[y*width+x]==expected);
  }
 }
 puts("PASS: FPM2 240x135 frame at both LCD sizes, exact pixels and letterbox bounds");
 for(int i=0;i<480*320;i++)buffer[i]=i;
 gfxPresent();assert(_tft.rows==320&&!memcmp(lcd,buffer,sizeof(lcd)));_tft.rows=0;gfxPresent();assert(!_tft.rows);
 buffer[42*480+50]=0x1234;gfxPresent();assert(_tft.rows==1&&lcd[42*480+50]==0x1234);
 usbPointer.visible=true;gfxPresent();assert(lcd[160*480+240]!=buffer[160*480+240]);
 _tft.rows=0;for(int i=0;i<200;i++)gfxPresent();assert(_tft.rows==0);
 assert(buffer[160*480+240]==(uint16_t)(160*480+240));usbPointer.x=300;usbPointer.y=190;gfxPresent();for(int y=160;y<179;y++)assert(!memcmp(lcd+y*480,buffer+y*480,960));
 _tft.rows=0;usbPointer.x=310;gfxPresent();assert(_tft.rows==19&&lcd[190*480+300]==buffer[190*480+300]);
 usbPointer.x=300;gfxPresent();buffer[190*480+300]=0xa55a;gfxPresent();assert(lcd[190*480+300]==0&&buffer[190*480+300]==0xa55a);usbPointer.visible=false;gfxPresent();assert(!memcmp(lcd,buffer,sizeof(lcd)));usbPointer={479,319,true};gfxPresent();usbPointer.visible=false;gfxPresent();assert(!memcmp(lcd,buffer,sizeof(lcd)));
 composite=true;firstPresent=true;auto rows=_tft.rows;gfxPresent();assert(compositePresents==1&&rows==_tft.rows);
 desktop=true;gfxPresent();assert(lastDelta.full && compositePresents==2);
 for(int n=0;n<60;n++)gfxPresent();
 assert(compositePresents==2);
 statusDirty=true;gfxPresent();assert(compositePresents==3 && !lastDelta.full && lastDelta.count==1 && lastDelta.rect[0].bottom==28);
 buffer[62*480+73]^=0x1234;buffer[63*480+40]^=0xff00;gfxPresent();
 assert(compositePresents==4 && !lastDelta.full && lastDelta.count==1 && lastDelta.rect[0].top==62 && lastDelta.rect[0].bottom==64);
 assert(!memcmp(buffer,shadow,sizeof(buffer)));
 busy=true;buffer[255*480+60]^=0x00ff;gfxPresent();assert(compositePresents==4 && memcmp(buffer,shadow,sizeof(buffer)));
 busy=false;gfxPresent();assert(compositePresents==5 && lastDelta.full && !memcmp(buffer,shadow,sizeof(buffer)));
 for(int i=0;i<20;i++)buffer[480*i*3]^=0x7bef;
 gfxPresent();assert(compositePresents==6 && lastDelta.full && !memcmp(buffer,shadow,sizeof(buffer)));
 puts("PASS: VGA idle, status-only transfer, merged client rows, busy retry and damage overflow");
 puts("PASS: actual LCD pointer is composed before SPI DMA, has no background-only erase, stationary pointer sends no pixels, base restored after DMA, horizontal/vertical movement, unplug, redraw and edge clipping");
}
'''
p=build/'pointer_actual.cpp';p.write_text(pre+s[s.index('static __attribute__((noinline,noclone)) void gfxCursor('):end]+test);exe=build/'test_pointer'
subprocess.run(['g++','-std=c++17','-g','-fno-pie','-no-pie','-fsanitize=address,undefined','-I'+str(base.parent.parent/'shared_components/freslest_video/include'),str(p),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
