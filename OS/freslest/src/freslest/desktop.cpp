#include "desktop.h"
namespace fpm2 {bool active();}
#include "fmui_paint.h"
#include "ui_layout.h"
#include "frestore.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "apps.h"
#include "ble_advertising.h"
#include "install_notice.h"
#include "system_status.h"
#include "text_entry.h"
#include "usb_storage.h"
#include "system_actions.h"
#include <WiFi.h>
#include <esp_app_desc.h>
#include <esp_attr.h>
#include <freslest_hid.h>
#include <freslest_video.h>
#include <vga_pixels.h>

namespace {
using fmui::Rect;
fmui::Layout layout{640,480};
constexpr int MaxWindows=4, InstalledPage=12;
constexpr uint16_t Dark=fmui::rgb(0x10151f), White=0xffff, Blue=fmui::rgb(0x34586b), Accent=fmui::rgb(0x79d3fa);
// This navy LCD shade quantizes to green (0x04) in RGB332. Select black
// at paint time, before the bus code becomes indistinguishable from real green.
uint16_t shellBlack(){return layout.vga()?0:Dark;}
struct Shortcut { const char *name; AppId app; uint16_t color; fmui::Icon icon; };
constexpr Shortcut shortcuts[]={
    {"Files", APP_FILES, fmui::rgb(0x368dd3), fmui::Files},
    {"Fres3Party", APP_FRESTORE, fmui::rgb(0x8957ca), fmui::Party},
    {"Manager", APP_MANAGER, fmui::rgb(0x259b90), fmui::Manager},
    {"Settings", APP_SETTINGS, fmui::rgb(0x627a93), fmui::Settings},
    {"Games", APP_GAME_MENU, fmui::rgb(0xc86b44), fmui::Games},
    {"Video Player", APP_VIDEO, fmui::rgb(0x3566ce), fmui::Video},
    {"Calculator", APP_CALC, fmui::rgb(0x4182a4), fmui::Calculator},
    {"Notepad", APP_NOTE, fmui::rgb(0x8d99a4), fmui::Note},
    {"Terminal", APP_TERMINAL, fmui::rgb(0x536982), fmui::Terminal},
    {"Paint", APP_PAINT, fmui::rgb(0x2d9a94), fmui::Paint},
    {"Clock", APP_CLOCK, fmui::rgb(0xb47847), fmui::Clock},
    {"Browser", APP_BROWSER, fmui::rgb(0x477fae), fmui::Browser},
    {"Camera", APP_CAMERA, fmui::rgb(0x93678e), fmui::Camera},
    {"Installed Apps", APP_FRESTORE_APPS, fmui::rgb(0x8265bc), fmui::Apps},
    {"USB Update", APP_FRESLEST_UPDATE, fmui::rgb(0x537e86), fmui::Update},
    {"Wi-Fi Update", APP_NETWORK_UPDATE, fmui::rgb(0x447d9a), fmui::Update},
    {"System Info", APP_SYSINFO, fmui::rgb(0x657a9e), fmui::Info},
    {"Wi-Fi", APP_SET_WIFI, fmui::rgb(0x3f88ad), fmui::Wifi},
    {"Music Player", APP_MUSIC, fmui::rgb(0x9e5080), fmui::Music},
    {"Power", APP_SYSTEM_ACTION, fmui::rgb(0x5e7690), fmui::Settings},
};
constexpr int Count=sizeof(shortcuts)/sizeof(*shortcuts);
constexpr int slotFor(AppId id){
    for(int i=0;i<Count;++i)if(shortcuts[i].app==id)return i;
    return -1;
}
constexpr int AppsSlot=slotFor(APP_FRESTORE_APPS);
static_assert(AppsSlot>=0);
struct Window {int shortcut; Rect box; AppId page; bool minimized; char id[25],name[35];uint16_t *saved; AppId headerPage{},footerPage{}; char heading[52]{},leftHint[86]{},rightHint[70]{};};
EXT_RAM_BSS_ATTR Window windows[MaxWindows];
int count=0,selection=0,taskSelection=-1,dragX=0,dragY=0;
unsigned installedOffset=0, installedCount=0;
EXT_RAM_BSS_ATTR char installedNames[InstalledPage][35]{}, installedIds[InstalledPage][25]{};
uint32_t statusAt=0, catalogAt=0, shellTime=0;
// A single title underline for the front window, drawn in six bounded steps.
// The application owns its client immediately, with no delay or extra sprite.
struct Launch { AppId page=APP_MENU; uint32_t start=0; int step=6; };
Launch launch;
void cancelLaunch(){launch={};}
bool memoryLimit=false;
bool dirty=true, dragging=false, resizing=false, ready=false, windowLimit=false, statusDirty=true;
const char *noticeShown=nullptr;
char statusLine[60]="";
lgfx::LGFX_Sprite canvas;

void caption(Rect box,const char *value,uint16_t fg=White,uint16_t bg=shellBlack(),fmui::Align align=fmui::Left){
    fmui::text(static_cast<lgfx::LGFXBase&>(canvas),box,value,fg,bg,align);
}
bool fullScreen(AppId page) {
    switch (page) {
    case APP_SYSTEM_ACTION: case APP_CAMERA: case APP_USB_TRANSFER: case APP_FRESLEST_UPDATE: case APP_NETWORK_UPDATE:
    case APP_DINO: case APP_TETRIS: case APP_SNAKE: case APP_MINES:
    case APP_2048: case APP_DOOM: case APP_NES_PLAYER: return true;
    default: return false;
    }
}
bool active(){return count && !windows[count-1].minimized;}
void rememberPage(){if(active() && app!=APP_MENU)windows[count-1].page=app;}
// Only independent app models can remain resident. The shared signed-card
// reader and exclusive hardware clients re-enter through their own launchers.
bool canSuspend(AppId page){
    switch(page){
    case APP_NOTE:case APP_PAINT:case APP_CLOCK:case APP_CALC:case APP_TERMINAL:
    case APP_MANAGER:case APP_TEST_BUTTONS:case APP_GAME_MENU:case APP_FILES:
    case APP_SETTINGS:case APP_SET_THEME:case APP_SET_BRIGHTNESS:case APP_SET_SOUND:
    case APP_SET_WIFI:case APP_BROWSER:case APP_SYSINFO:return true;
    default:return false;
    }
}
bool saveResident(){
    if(!count || app==APP_MENU || !canSuspend(app))return true;
    Window &w=windows[count-1];
    if(w.saved)return true;
    w.page=app;w.saved=gfxCaptureClient();
    memoryLimit=!w.saved;dirty=true;return w.saved!=nullptr;
}
void restore(Window &w,bool suspend){
    bool resume=w.saved!=nullptr;
    appWindowTransition(w.page,suspend,resume);
    if(resume){gfxRestoreClient(w.saved);w.saved=nullptr;}
    if(w.id[0] && w.page==APP_FRESTORE_APPS)frestoreOpenInstalled(w.id);
}
void focus(int i){
    cancelLaunch();
    taskSelection=-1;
    if(i==count-1){
        if(!active()){
            windows[i].minimized=false;
            if(app!=windows[i].page || windows[i].saved)restore(windows[i],false);
            dirty=true;
        }
        return;
    }
    rememberPage();
    if(!saveResident())return;
    bool suspend=windows[count-1].saved!=nullptr;
    Window w=windows[i];
    for(int j=i;j<count-1;++j)windows[j]=windows[j+1];
    w.minimized=false;
    windows[count-1]=w;
    restore(windows[count-1],suspend);
    dirty=true;
}
void minimize(){
    cancelLaunch();
    rememberPage();
    if(active()){
        windows[count-1].minimized=true;
        if(app==APP_MUSIC||app==APP_VIDEO)appWindowTransition(APP_MENU,false,false);
    }
    dragging=resizing=false;
    dirty=true;
}
void closeTop(){
    cancelLaunch();
    taskSelection=-1;
    if(count){gfxReleaseClient(windows[count-1].saved);--count;}
    if(active())restore(windows[count-1],false);else appWindowTransition(APP_MENU,false,false);
    memoryLimit=false;
    dragging=resizing=windowLimit=false;dirty=true;
}
void refreshInstalled(){
    int start=selection/layout.capacity()*layout.capacity();
    unsigned offset=start>Count?unsigned(start-Count):0;
    char names[InstalledPage][35]{},ids[InstalledPage][25]{};
    unsigned n=frestoreInstalledPage(false,offset,names,ids,InstalledPage);
    if(n!=installedCount || offset!=installedOffset || memcmp(ids,installedIds,sizeof(ids)) || memcmp(names,installedNames,sizeof(names)))dirty=true;
    installedOffset=offset;installedCount=n;
    memcpy(installedNames,names,sizeof(names));memcpy(installedIds,ids,sizeof(ids));
}
int itemCount(){return Count+installedOffset+installedCount;}
void select(int index){
    if(index<0)index=itemCount()-1;
    if(index>=Count && index/layout.capacity()!=selection/layout.capacity()){
        int old=selection;selection=index;refreshInstalled();
        if(index>=itemCount()){selection=old;refreshInstalled();index=0;}
    }
    selection=index>=itemCount()?0:index;
    if(selection<Count && installedOffset)refreshInstalled();
    dirty=true;
}
void open(int i){
    taskSelection=-1;
    const bool external=i>=Count;
    if(!external && shortcuts[i].app==APP_SYSTEM_ACTION){systemPowerMenu();dirty=true;return;}
    int slot=i-Count-installedOffset;
    if(external && (slot<0 || slot>=int(installedCount)))return;
    const char *id=external?installedIds[slot]:"";
    for(int n=0;n<count;++n)if(windows[n].shortcut==(external?Count:i) && !strcmp(windows[n].id,id)){focus(n);return;}
    if(count==MaxWindows){windowLimit=dirty=true;return;}
    rememberPage();if(!saveResident())return;
    bool suspend=count && windows[count-1].saved;
    AppId target=external?APP_FRESTORE_APPS:shortcuts[i].app;
    Window &w=windows[count];w={external?Count:i,layout.window(count),target,false,{},{},nullptr};
    snprintf(w.name,sizeof(w.name),"%s",external?installedNames[slot]:shortcuts[i].name);
    snprintf(w.id,sizeof(w.id),"%s",id);++count;
    appWindowTransition(target,suspend,false);if(external)frestoreOpenInstalled(id);
    launch=fullScreen(app)?Launch{}:Launch{app,shellTime,0};
    dirty=true;
}
void updateStatus(uint32_t now){
    if(now-statusAt<2000 && statusAt)return;
    statusAt=now;
    struct tm clock{};char time[6]="--:--",temp[16]="Chip N/A",line[60];
    if(rtcGetLocal(clock))strftime(time,sizeof(time),"%H:%M",&clock);
    float c=temperatureRead();if(isfinite(c) && c>-40 && c<126)snprintf(temp,sizeof(temp),"Chip %.0fC",c);
    snprintf(line,sizeof(line),"%s  %s  %s",WiFi.status()==WL_CONNECTED?"Wi-Fi":uiLabel("Offline"),temp,time);
    if(strcmp(line,statusLine)){strcpy(statusLine,line);statusDirty=true;}
}
bool hit(Rect r){return r.contains(usbPointer.x,usbPointer.y);}
bool handleShell(uint32_t now){
    bool click=usbPointer.visible && usbPointer.click;
    if(!active() && (now-catalogAt>=1500 || !catalogAt)){catalogAt=now;refreshInstalled();if(selection>=itemCount())select(0);}
    if(dragging||resizing){
        if(!active()||!usbPointer.left||!usbPointer.visible){dirty=true;dragging=resizing=false;}
        else{
            Rect &r=windows[count-1].box;
            if(dragging){r.x=constrain(usbPointer.x-dragX,0,layout.width-r.w);r.y=constrain(usbPointer.y-dragY,layout.status(),layout.task()-r.h);}
            else {r.w=constrain(usbPointer.x-r.x+1,320,layout.width-r.x);r.h=constrain(usbPointer.y-r.y+1,220,layout.task()-r.y);}
            // During a gesture the VGA layer owns the live outline.
            // Recompose the actual client once, on release.
        }
        return true;
    }
    if(!textEntryActive() && app!=APP_TEST_BUTTONS && usbInputTasks()){
        if(active()){minimize();taskSelection=count-1;}
        else if(count){taskSelection=(taskSelection+1)%count;dirty=true;}
        return true;
    }
    if(textEntryActive())return false;
    if(click && usbPointer.y>=layout.task()){
        if(usbPointer.x<36){if(active())minimize();else select(selection+layout.capacity());}
        else {int i=(usbPointer.x-36)/layout.taskWidth();if(i<count)focus(i);
            else if(!active() && usbPointer.x>=layout.width-82)select((selection/layout.capacity()+1)*layout.capacity());}
        return true;
    }
    if(active()){
        auto &r=windows[count-1].box;
        if(click && hit(r)){
            int ly=usbPointer.y-r.y,rx=r.x+r.w-usbPointer.x;
            if(ly<layout.client(r).y-r.y){
                cancelLaunch();
                if(rx<=24)closeTop();
                else if(rx<=48)minimize();
                else if(layout.vga() && rx<=72){r=r.w==layout.width?layout.window(count-1):Rect{0,layout.status(),layout.width,layout.task()-layout.status()};dirty=true;}
                else if(layout.vga()){dragX=usbPointer.x-r.x;dragY=ly;dragging=true;}
                return true;
            }
            if(layout.vga() && rx<=10 && r.y+r.h-usbPointer.y<=10){resizing=true;return true;}
            return false;
        }
        if(!click)return false;
        for(int i=count-2;i>=0;--i)if(!windows[i].minimized&&hit(windows[i].box)){focus(i);return true;}
    }
    int cap=layout.capacity(),base=selection/cap*cap;
    if(!active()){
        if(count && (bFire.pressed() || (taskSelection<0 && bBack.pressed()))){taskSelection=0;dirty=true;return true;}
        if(taskSelection>=0){
            if(bBack.pressed()){taskSelection=-1;dirty=true;return true;}
            if(bRight.pressed()||bDown.pressed())taskSelection=(taskSelection+1)%count;
            if(bLeft.pressed()||bUp.pressed())taskSelection=(taskSelection+count-1)%count;
            if(bOk.pressed())focus(taskSelection);
            dirty=true;return true;
        }
        int d=bDown.pressed()?layout.columns():bUp.pressed()?-layout.columns():bRight.pressed()?1:bLeft.pressed()?-1:usbPointer.wheel<0?1:usbPointer.wheel>0?-1:0;
        if(d)select(selection+d);
        if(bOk.pressed()){open(selection);return true;}
    }
    if(click){
        for(int i=0;i<cap && base+i<itemCount();++i)if(hit(layout.icon(i))){select(base+i);open(selection);return true;}
    }
    return !active()||click;
}

} // namespace

void desktopLocaleChanged(){dirty=statusDirty=true;statusAt=0;}
void desktopBegin() {
    if(freslest_video_output()!=FRESLEST_DISPLAY_VGA)layout={FRESLEST_LCD_WIDTH,FRESLEST_LCD_HEIGHT};
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    ready = fmui::prepareAtlas() && canvas.createSprite(layout.width, layout.height) != nullptr;
    if (ready) {
        canvas.setTextWrap(false);
        canvas.setSwapBytes(false);
    } else Serial.println("FMUI framebuffer unavailable; using the recovery menu.");
}
int desktopWidth(){return layout.width;}
int desktopHeight(){return layout.height;}
bool desktopVisible() { return !fpm2::active() && ready && !fullScreen(app) && (app == APP_MENU || count); }
bool desktopHasWindow() { return ready && active() && app != APP_MENU && !fullScreen(app); }
bool desktopOpenApp(uint8_t target){
    if(!desktopHasWindow())return false;
    int slot=slotFor(AppId(target));
    if(slot<0)return false;
    open(slot);
    return desktopHasWindow() && app==target;
}
bool desktopCloseModal() {
    if (!ready || !count) return false;
    closeTop();
    return true;
}
const uint16_t *desktopPixels() { return static_cast<const uint16_t *>(canvas.getBuffer()); }

void desktopWindowHeader(const char *title){
    if(!desktopHasWindow())return;
    Window &win=windows[count-1];
    if(win.headerPage==app && !strcmp(win.heading,title))return;
    win.headerPage=app;snprintf(win.heading,sizeof(win.heading),"%s",title);
    if(layout.vga() && win.box.h==layout.window(0).h)win.box.h-=uiHeaderHeight(tft.width());
    dirty=true;
}
void desktopWindowHints(const char *left,const char *right){
    if(!desktopHasWindow())return;
    Window &win=windows[count-1];
    if(win.footerPage==app && !strcmp(win.leftHint,left) && !strcmp(win.rightHint,right))return;
    win.footerPage=app;snprintf(win.leftHint,sizeof(win.leftHint),"%s",left);
    snprintf(win.rightHint,sizeof(win.rightHint),"%s",right);dirty=true;
}
int desktopContentHeight(int original){
    if(!layout.vga() && desktopHasWindow() && tft.width()==layout.width && (app==APP_MANAGER || app==APP_CALC || app==APP_TEST_BUTTONS))
        return layout.client(windows[count-1].box).h;
    return original;
}
static Rect clientSource(const Window &win){
    int w=tft.width(),h=tft.height();
    // Keyboard input uses the same header, footer and client as its parent.
    if(win.headerPage==app && layout.vga()){int top=uiHeaderHeight(w);return {0,top,w,h-top};}
    if(!layout.vga() && w==layout.width){
        if(win.headerPage==app && win.footerPage==app){int top=uiHeaderHeight(w);return {0,top,w,h-top-24};}
        h=desktopContentHeight(h);
    }
    return {0,0,w,h};
}
// Keep the video and its controls in the same coordinate system after a
// VGA window resize. Pointer input must ignore the letterbox margins.
static Rect clientTarget(const Window &win, Rect src){
    Rect dest=layout.client(win.box);
    if(app!=APP_VIDEO || src.w<=0 || src.h<=0)return dest;
    if(dest.w*src.h>dest.h*src.w){
        const int width=std::max(1,dest.h*src.w/src.h);
        dest.x+=(dest.w-width)/2;dest.w=width;
    }else{
        const int height=std::max(1,dest.w*src.h/src.w);
        dest.y+=(dest.h-height)/2;dest.h=height;
    }
    return dest;
}
void desktopUpdate(uint32_t now) {
    shellTime=now;
    if(launch.page!=app)cancelLaunch();
    updateStatus(now);
    if (handleShell(now) || !desktopHasWindow()) return;
    const auto &w = windows[count - 1];
    const UsbPointer saved = usbPointer;
    const Rect src=clientSource(w);
    const Rect r=clientTarget(w,src);
    usbPointer.visible &= hit(r);
    usbPointer.x=src.x+(usbPointer.x-r.x)*src.w/r.w;
    usbPointer.y=src.y+(usbPointer.y-r.y)*src.h/r.h;
    if (!usbPointer.visible) {
        usbPointer.left = usbPointer.click = usbPointer.rightClick = false;
        usbPointer.wheel = 0;
        if (saved.rightClick && app != APP_FILES && app != APP_BROWSER) bBack.pressedEdge = false;
    }
    appLoop(now);
    usbPointer = saved;
    if (app == APP_SYSTEM_ACTION) {dirty=true;return;}
    if (app == APP_MENU || app == APP_APPS) closeTop();
    else rememberPage();
}

namespace {
const Shortcut &windowIcon(const Window &win){return shortcuts[win.shortcut<Count?win.shortcut:AppsSlot];}
// The sprite stores RGB565 in display byte order. Drawing in place preserves
// the real wallpaper underneath translucent corner and letter edges.
uint16_t *scanline(int y){
    return static_cast<uint16_t *>(canvas.getBuffer())+layout.width*y;
}
uint16_t backgroundAt(int x,int y){
    return __builtin_bswap16(scanline(y)[x]);
}
int iconCoverage(const uint8_t *mask,int fx,int fy){
    int index=(fy>>4)*fmui::GlyphSize+(fx>>4);
    int tx=fx&15,ty=fy&15;
    auto sampleRow=[&](int i){
        return (16-tx)*fmui::coverage(mask,i)+tx*fmui::coverage(mask,i+1);
    };
    return ((16-ty)*sampleRow(index)+ty*sampleRow(index+fmui::GlyphSize)+128)>>8;
}
void drawIcon(int x,int y,int size,const Shortcut &item){
    const uint16_t top=fmui::mix(item.color,White,1,4),bottom=fmui::mix(item.color,Dark,2,5);
    const int radius=std::max(4,size/4);
    const int extent=std::max(10,(size*3+2)/5),origin=(size-extent)/2;
    const uint8_t *glyph=fmui::masks+item.icon*fmui::GlyphSize*fmui::GlyphSize/2;
    // All shell tiles are at most 46 px (28 px of glyph ink).
    uint16_t axis[28];
    for(int i=0;i<extent;++i)
        axis[i]=std::clamp((2*i+1)*fmui::GlyphSize*8/extent-8,0,(fmui::GlyphSize-1)*16-1);
    for(int row=0;row<size;++row){
        uint16_t base=fmui::mix(top,bottom,row,size-1);
        uint16_t rim=fmui::mix(base,row<size/2?White:Dark,1,5);
        uint16_t shades[8];fmui::palette(shades,base,White);
        int edgeY=std::min(row,size-1-row),dy=std::max(0,radius-edgeY);
        uint16_t *out=scanline(y+row)+x;
        for(int col=0;col<size;++col){
            int edgeX=std::min(col,size-1-col),dx=std::max(0,radius-edgeX);
            int distance=dx*dx+dy*dy,edge=radius*radius+radius-distance;
            if(edge<=0)continue;
            uint16_t color=base;
            if(edgeX==0 || edgeY==0 || distance>(radius-1)*(radius-1)){
                color=edge>=2*radius?rim:fmui::mix(__builtin_bswap16(out[col]),rim,edge,2*radius);
            }else if(row>=origin && row<origin+extent && col>=origin && col<origin+extent){
                color=shades[iconCoverage(glyph,axis[col-origin],axis[row-origin])];
            }
            out[col]=__builtin_bswap16(color);
        }
    }
}
void wallpaper(){
    int w=layout.width,top=layout.status(),h=layout.task()-top;
    uint16_t low=darkMode?fmui::rgb(0x11253d):fmui::rgb(0xe2eff6);
    uint16_t high=darkMode?fmui::rgb(0x508698):fmui::rgb(0x80aec9);
    uint16_t tones[64];
    for(int i=0;i<64;++i)tones[i]=__builtin_bswap16(fmui::mix(low,high,i,63));
    const int step=65536/w;
    for(int row=0;row<h;++row){
        int level=row*24/h;
        int ridge=w+w/6-row*w/(2*h)-(row*row/h)*w/h;
        int phase=-ridge*step;
        uint16_t *out=scanline(top+row);
        for(int col=0;col<w;++col,phase+=step){
            int t=phase>>8;
            // Light gathers on the near lip of a curved fold, then fades
            // into a second blue plane on its far side.
            int fold=t<0?std::max(0,28+(t>>1)):std::min(35,6+(t>>2));
            out[col]=tones[level+fold];
        }
    }
    if(layout.vga()){
        int x=w/2+47,y=top+h/2;
        uint16_t bg=backgroundAt(x,y);
        fmui::text(static_cast<lgfx::LGFXBase&>(canvas),{x-77,y-26,155,30},"Freslest",
                       darkMode?fmui::rgb(0xd1e7ef):shellBlack(),bg,fmui::Center);
        char version[48];snprintf(version,sizeof(version),"Freslest OS %s",esp_app_get_description()->version);
        caption({x-77,y+4,155,18},version,darkMode?fmui::rgb(0xb2cdd8):shellBlack(),bg,fmui::Center);
    }
}
void statusBar(){
    int w=layout.width,h=layout.status(),y=(h-9)/2;
    canvas.fillRect(0,0,w,h,shellBlack());
    canvas.fillRoundRect(8,y,3,10,1,Accent);canvas.fillRoundRect(13,y,6,3,1,White);
    canvas.fillRect(13,y+5,4,2,Accent);
    caption({25,0,w/2-25,h},"Freslest OS");
    caption({w/2,0,w-w/2-8,h},statusLine,fmui::rgb(0xc4d6e0),shellBlack(),fmui::Right);
}
void copyClient(const uint16_t *pixels,int stride,Rect src,Rect dest){
    if(src.w==dest.w && src.h==dest.h && src.w==stride){
        canvas.pushImage(dest.x,dest.y,dest.w,dest.h,pixels+src.y*stride);return;
    }
    auto *out=static_cast<uint16_t*>(canvas.getBuffer());
    for(int y=0;y<dest.h;++y){
        auto *dst=out+(dest.y+y)*layout.width+dest.x;
        const auto *row=pixels+(src.y+y*src.h/dest.h)*stride+src.x;
        if(src.w==dest.w)memcpy(dst,row,2*dest.w);
        else for(int x=0;x<dest.w;++x)dst[x]=row[x*src.w/dest.w];
    }
}
void activeClient(const uint16_t *pixels){
    const Window &win=windows[count-1];
    Rect src=clientSource(win),dest=clientTarget(win,src),box=layout.client(win.box);
    if(dest.w!=box.w || dest.h!=box.h)canvas.fillRect(box.x,box.y,box.w,box.h,0);
    copyClient(pixels,tft.width(),src,dest);
}
void titleLine(Rect r,int step){
    int y=r.y+layout.title()-2;
    uint16_t line=darkMode?Accent:fmui::rgb(0x006a83);
    canvas.fillRect(r.x+3,y,(r.w-6)*(7-(6-step)*(6-step)/6)/7,2,line);
}
void controls(const Window &win,bool focused){
    Rect r=win.box;int h=layout.title(),right=r.x+r.w,cy=r.y+h/2;
    uint16_t panel=darkMode?fmui::rgb(0x283a4e):fmui::rgb(0xd7e4ee);
    if(!focused)panel=fmui::mix(panel,Dark,1,4);
    uint16_t ink=darkMode?White:shellBlack();
    if(layout.vga())canvas.fillRoundRect(r.x+3,r.y+4,r.w,r.h,7,0);
    canvas.fillRoundRect(r.x,r.y,r.w,r.h,6,panel);
    if(focused)titleLine(r,launch.step);
    drawIcon(r.x+4,r.y+2,h-4,windowIcon(win));
    int start=r.x+h+6,end=right-(layout.vga()?73:49);
    caption({start,r.y,end-start,h},win.heading[0] && win.headerPage==(focused?app:win.page)?win.heading:(win.shortcut<Count?uiLabel(win.name):win.name),ink,panel);
    canvas.fillRect(right-40,cy+2,8,1,ink);
    if(layout.vga())canvas.drawRoundRect(right-65,cy-4,9,8,2,ink);
    canvas.fillRoundRect(right-21,cy-7,16,14,4,fmui::rgb(0xb75265));
    canvas.drawLine(right-16,cy-3,right-10,cy+3,White);canvas.drawLine(right-10,cy-3,right-16,cy+3,White);
}
void taskbar(){
    int w=layout.width,y=layout.task(),h=layout.height-y;
    canvas.fillRect(0,y,w,h,shellBlack());canvas.fillRect(0,y,w,1,fmui::rgb(0x384958));
    drawIcon(8,y+(h-18)/2,18,shortcuts[AppsSlot]);
    for(int i=0;i<count;++i){
        int tw=layout.taskWidth(),x=36+i*tw;
        bool front=i==count-1 && active();
        uint16_t panel=front?Blue:fmui::rgb(0x243144);
        canvas.fillRoundRect(x,y+2,tw-3,h-4,5,panel);
        drawIcon(x+3,y+(h-17)/2,17,windowIcon(windows[i]));
        if(layout.vga())caption({x+25,y,tw-30,h},windows[i].shortcut<Count?uiLabel(windows[i].name):windows[i].name,White,panel);
        if(i==taskSelection)canvas.drawRoundRect(x,y+2,tw-3,h-4,5,Accent);
        if(front)canvas.fillRect(x+4,y+h-3,tw-11,2,Accent);
    }
    if(!layout.vga() && active() && windows[count-1].footerPage==app){
        const auto &win=windows[count-1];
        int x=40+count*layout.taskWidth(),right=std::min(w/3,fmui::textWidth(win.rightHint));
        caption({x,y,w-right-x-16,h},win.leftHint,fmui::rgb(0xc1d3df));
        caption({w-7-right,y,right,h},win.rightHint,Accent,Dark,fmui::Right);
    }else if(!active()){
        char page[22];snprintf(page,sizeof(page),uiLabel("Page %d  >"),1+selection/layout.capacity());
        caption({w-82,y,74,h},page,Accent,shellBlack(),fmui::Right);
    }
}
void drawNotice(const char *notice){
    if(!notice && !windowLimit && !memoryLimit)return;
    int y=layout.task()-18;
    canvas.fillRect(0,y,layout.width,18,shellBlack());
    caption({6,y,layout.width-12,18},notice?notice:uiLabel(memoryLimit?"Insufficient PSRAM to suspend window.":"Close a window first."));
}
}
bool desktopAnimate(fl_damage_t *screen){
    if(launch.step>=6 || launch.page!=app || !desktopHasWindow() || dragging || resizing)return false;
    int next=int(std::min<uint32_t>(6,(shellTime-launch.start)/24));
    if(next<=launch.step)return false;
    Rect r=windows[count-1].box;
    titleLine(r,launch.step=next);
    if(screen)fl_damage_add(screen,r.x+3,r.y+layout.title()-2,r.w-6,2);
    return true;
}
bool desktopPatch(const uint16_t *pixels,const fl_damage_t &damage,fl_damage_t &screen){
    if(dirty || !layout.vga() || installNoticeText()!=noticeShown || noticeShown || windowLimit || memoryLimit)return false;
    // Status-only changes also happen when every window is minimized.
    if(!desktopHasWindow()){
        if(!desktopVisible() || damage.full || damage.count)return false;
        if(statusDirty){statusBar();fl_damage_add(&screen,0,0,layout.width,layout.status());statusDirty=false;}
        return true;
    }
    const Window &win=windows[count-1];
    Rect r=layout.client(win.box),src=clientSource(win);
    if(r.w!=src.w || r.h!=src.h)return false;
    if(statusDirty){statusBar();fl_damage_add(&screen,0,0,layout.width,layout.status());statusDirty=false;}
    if(damage.full){activeClient(pixels);fl_damage_add(&screen,r.x,r.y,r.w,r.h);}
    else for(unsigned i=0;i<damage.count;++i){
        auto d=damage.rect[i];
        int top=std::max<int>(d.top,src.y),end=std::min<int>(d.bottom,src.y+src.h);
        int left=std::max<int>(d.left,0), right=std::min<int>(d.right,src.w);
        if(top>=end || left>=right)continue;
        if(left==0 && right==src.w)
            canvas.pushImage(r.x,r.y+top-src.y,src.w,end-top,pixels+top*src.w);
        else for(int y=top;y<end;++y)canvas.pushImage(r.x+left,r.y+y-src.y,right-left,1,pixels+y*src.w+left);
        fl_damage_add(&screen,r.x+left,r.y+top-src.y,right-left,end-top);
    }
    return true;
}
bool desktopCompose(const uint16_t *pixels,bool changed){
    const char *notice=installNoticeText();
    if(!dirty && notice==noticeShown){
        bool status=statusDirty;
        if(status){statusBar();statusDirty=false;}
        if(changed && desktopHasWindow()){activeClient(pixels);drawNotice(notice);return true;}
        return status;
    }
    dirty=statusDirty=false;noticeShown=notice;
    if(!active() || layout.vga()){
        wallpaper();
        int cap=layout.capacity(),base=selection/cap*cap;
        for(int n=0;n<cap && base+n<itemCount();++n){
            int i=base+n,ext=i-Count-int(installedOffset);
            if(i>=Count && (ext<0 || ext>=int(installedCount)))continue;
            const auto &item=i<Count?shortcuts[i]:shortcuts[AppsSlot];
            const char *name=i<Count?uiLabel(item.name):installedNames[ext];
            Rect r=layout.icon(n);
            int size=std::min(layout.vga()?46:layout.width==320?31:42,r.h-18);
            int x=r.x+(r.w-size)/2,y=r.y+std::max(2,(r.h-size-17)/2);
            if(i==selection && !active()){
                canvas.fillRoundRect(x-4,y-3,size+8,size+7,9,Blue);
                canvas.drawRoundRect(x-4,y-3,size+8,size+7,9,Accent);
            }
            drawIcon(x,y,size,item);
            uint16_t backdrop=backgroundAt(r.x+r.w/2,y+size+10);
            caption({r.x+3,y+size+3,r.w-6,15},name,darkMode?White:shellBlack(),backdrop,fmui::Center);
        }
    }
    statusBar();
    if(active())for(int i=layout.vga()?0:count-1;i<count;++i){
        const Window &win=windows[i];if(win.minimized)continue;
        controls(win,i==count-1);
        if(i==count-1)activeClient(pixels);
        else if(win.saved){
            const int top=win.headerPage==win.page?uiHeaderHeight(480):0;
            copyClient(win.saved,480,{0,top,480,320-top},layout.client(win.box));
        }
    }
    taskbar();drawNotice(notice);return true;
}

bool desktopDrag(int &x,int &y,int &w,int &h){
    if(!(dragging||resizing) || !layout.vga() || !desktopHasWindow())return false;
    auto r=windows[count-1].box;
    x=r.x;y=r.y;w=r.w;h=r.h;return true;
}
