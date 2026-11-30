#include "desktop.h"
#include "fmui_layout.h"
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
#include <WiFi.h>
#include <esp_app_desc.h>
#include <freslest_hid.h>
#include <freslest_video.h>
#include <vga_pixels.h>

namespace {
using fmui::Rect;
fmui::Layout layout{640,480};
constexpr int MaxWindows=4, InstalledPage=12;
constexpr uint16_t Dark=fmui::rgb(0x10151f), White=0xffff, Blue=fmui::rgb(0x34586b), Accent=fmui::rgb(0x79d3fa);
struct Shortcut { const char *name; AppId app; uint16_t color; const char *symbol; };
constexpr Shortcut shortcuts[]={
 {"Files",APP_FILES,0x44b9,"F"},{"Fres3Party",APP_FRESTORE,0x7337,"P"},{"Manager",APP_MANAGER,0x348c,"M"},
 {"Settings",APP_SETTINGS,0x63af,"*"},{"Games",APP_GAME_MENU,0x9a88,"G"},{"Calculator",APP_CALC,0x02ed,"="},
 {"Notepad",APP_NOTE,0x536d,"N"},{"Terminal",APP_TERMINAL,0x426a,">"},{"Paint",APP_PAINT,0x5c50,"P"},
 {"Clock",APP_CLOCK,0x9450,"C"},{"Browser",APP_BROWSER,0x3b16,"B"},{"Camera",APP_CAMERA,0x7310,"C"},
 {"Installed Apps",APP_FRESTORE_APPS,0x7337,"+"},{"USB Update",APP_FRESLEST_UPDATE,0x434a,"U"},
 {"Wi-Fi Update",APP_NETWORK_UPDATE,0x434a,"W"},{"System Info",APP_SYSINFO,0x52cc,"i"},{"Wi-Fi",APP_SET_WIFI,0x3c96,"W"}
};
constexpr int Count=sizeof(shortcuts)/sizeof(*shortcuts);
struct Window {int shortcut; Rect box; AppId page; bool minimized; char id[25],name[35];uint16_t *saved;};
Window windows[MaxWindows];
int count=0,selection=0,taskSelection=-1,dragX=0,dragY=0;
unsigned installedOffset=0, installedCount=0;
char installedNames[InstalledPage][35]{}, installedIds[InstalledPage][25]{};
uint32_t statusAt=0, catalogAt=0;
bool memoryLimit=false;
bool dirty=true, dragging=false, resizing=false, ready=false, windowLimit=false, statusDirty=true;
const char *noticeShown=nullptr;
char statusLine[60]="";
lgfx::LGFX_Sprite canvas;

void label(int x, int y, const char *text, uint16_t color = White, int scale = 1) {
    canvas.setTextColor(color);
    canvas.setTextSize(scale);
    canvas.setCursor(x, y);
    canvas.print(text);
}
bool fullScreen(AppId page) {
    switch (page) {
    case APP_CAMERA: case APP_USB_TRANSFER: case APP_FRESLEST_UPDATE: case APP_NETWORK_UPDATE:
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
    rememberPage();
    if(active())windows[count-1].minimized=true;
    dragging=resizing=false;
    dirty=true;
}
void closeTop(){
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
    dirty=true;
}
void updateStatus(uint32_t now){
    if(now-statusAt<2000 && statusAt)return;
    statusAt=now;
    struct tm clock{};char time[6]="--:--",temp[16]="Chip N/A",line[60];
    if(rtcGetLocal(clock))strftime(time,sizeof(time),"%H:%M",&clock);
    float c=temperatureRead();if(isfinite(c) && c>-40 && c<126)snprintf(temp,sizeof(temp),"Chip %.0fC",c);
    snprintf(line,sizeof(line),"%s  %s  %s",WiFi.status()==WL_CONNECTED?"Wi-Fi":"Offline",temp,time);
    if(strcmp(line,statusLine)){strcpy(statusLine,line);statusDirty=true;}
}
bool hit(Rect r){return r.contains(usbPointer.x,usbPointer.y);}
bool handleShell(uint32_t now){
    bool click=usbPointer.visible && usbPointer.click;
    if(!active() && (now-catalogAt>=1500 || !catalogAt)){catalogAt=now;refreshInstalled();if(selection>=itemCount())select(0);}
    if(dragging||resizing){
        if(!active()||!usbPointer.left||!usbPointer.visible)dragging=resizing=false;
        else{
            Rect &r=windows[count-1].box;
            if(dragging){r.x=constrain(usbPointer.x-dragX,0,layout.width-r.w);r.y=constrain(usbPointer.y-dragY,layout.status(),layout.task()-r.h);}
            else {r.w=constrain(usbPointer.x-r.x+1,320,layout.width-r.x);r.h=constrain(usbPointer.y-r.y+1,220,layout.task()-r.y);}
            dirty=true;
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
        else {int i=(usbPointer.x-36)/layout.taskWidth();if(i<count)focus(i);}
        return true;
    }
    if(active()){
        auto &r=windows[count-1].box;
        if(click && hit(r)){
            int ly=usbPointer.y-r.y,rx=r.x+r.w-usbPointer.x;
            if(ly<layout.client(r).y-r.y){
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
        if(usbPointer.y>=layout.task()-18 && usbPointer.y<layout.task()){select(base+cap);return true;}
        for(int i=0;i<cap && base+i<itemCount();++i)if(hit(layout.icon(i))){select(base+i);open(selection);return true;}
    }
    return !active()||click;
}

char terminalLine[32],terminalReply[76],terminalHistory[6][76];
unsigned terminalLength=0,terminalRows=0;
void appendTerminal(const char *text){
    if(terminalRows==6){memmove(terminalHistory,terminalHistory+1,5*sizeof(terminalHistory[0]));--terminalRows;}
    snprintf(terminalHistory[terminalRows++],76,"%.75s",text);
}
void drawTerminal(){
    tft.fillScreen(0x0842);drawHeader("Terminal");
    int w=tft.width(),h=tft.height();
    tft.setTextSize(1);tft.setTextColor(0xbff8);
    for(unsigned i=0;i<terminalRows;++i){tft.setCursor(10,54+i*18);tft.printf("%.*s",(w-20)/6,terminalHistory[i]);}
    tft.fillRoundRect(8,h-61,w-82,26,4,0x1084);
    tft.setCursor(13,h-51);tft.printf("> %s_",terminalLine);
    tft.fillRoundRect(w-68,h-61,60,26,4,Blue);tft.setCursor(w-55,h-51);tft.print("Enter");
    drawFooter("Type help for commands","Back");
}
} // namespace

void desktopBegin() {
    if(freslest_video_output()!=FRESLEST_DISPLAY_VGA)layout={FRESLEST_LCD_WIDTH,FRESLEST_LCD_HEIGHT};
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    ready = canvas.createSprite(layout.width, layout.height) != nullptr;
    if (ready) {
        canvas.setTextWrap(false);
        canvas.setSwapBytes(false);
    } else Serial.println("FMUI framebuffer unavailable; using the recovery menu.");
}
int desktopWidth(){return layout.width;}
int desktopHeight(){return layout.height;}
bool desktopVisible() { return ready && !fullScreen(app) && (app == APP_MENU || count); }
bool desktopHasWindow() { return ready && active() && app != APP_MENU && !fullScreen(app); }
bool desktopCloseModal() {
    if (!ready || !count) return false;
    closeTop();
    return true;
}
const uint16_t *desktopPixels() { return static_cast<const uint16_t *>(canvas.getBuffer()); }

void desktopUpdate(uint32_t now) {
    updateStatus(now);
    if (handleShell(now) || !desktopHasWindow()) return;
    const auto w = windows[count - 1];
    const UsbPointer saved = usbPointer;
    const Rect r=layout.client(w.box);
    usbPointer.visible &= hit(r);
    usbPointer.x=(usbPointer.x-r.x)*tft.width()/r.w;
    usbPointer.y=(usbPointer.y-r.y)*tft.height()/r.h;
    if (!usbPointer.visible) {
        usbPointer.left = usbPointer.click = usbPointer.rightClick = false;
        usbPointer.wheel = 0;
        if (saved.rightClick && app != APP_FILES && app != APP_BROWSER) bBack.pressedEdge = false;
    }
    appLoop(now);
    usbPointer = saved;
    if (app == APP_MENU || app == APP_APPS) closeTop();
    else rememberPage();
}

bool desktopPatch(const uint16_t *pixels,const fl_damage_t &damage,fl_damage_t &screen){
    if(dirty || !desktopHasWindow() || installNoticeText()!=noticeShown)return false;
    Rect r=layout.client(windows[count-1].box);
    if(r.w!=tft.width() || r.h!=tft.height())return false;
    if(statusDirty){canvas.fillRect(80,0,layout.width-80,layout.status(),Dark);
        label(layout.width-6*strlen(statusLine)-8,5,statusLine);fl_damage_add(&screen,80,0,layout.width-80,layout.status());statusDirty=false;}
    if(damage.full){canvas.pushImage(r.x,r.y,r.w,r.h,pixels);fl_damage_add(&screen,r.x,r.y,r.w,r.h);}
    else for(unsigned i=0;i<damage.count;++i){
        auto d=damage.rect[i];for(int y=d.top;y<d.bottom;++y)canvas.pushImage(r.x+d.left,r.y+y,d.right-d.left,1,pixels+y*r.w+d.left);
        fl_damage_add(&screen,r.x+d.left,r.y+d.top,d.right-d.left,d.bottom-d.top);
    }
    return true;
}
void drawIcon(int x,int y,int size,const Shortcut &s){
    canvas.fillRoundRect(x,y,size,size,6,s.color);
    int m=size/6,c=x+size/2,cy=y+size/2;
    switch(s.app){
    case APP_FILES:canvas.drawRect(x+m,cy-size/6,size-2*m,size/3,White);canvas.drawLine(x+m,cy-size/6-2,c,cy-size/6-2,White);break;
    case APP_MANAGER:canvas.drawLine(x+m,cy,c-2,cy,White);canvas.drawLine(c-2,cy,c,cy-m,White);canvas.drawLine(c,cy-m,c+3,cy+m,White);canvas.drawLine(c+3,cy+m,x+size-m,cy-m,White);break;
    case APP_GAME_MENU:canvas.drawRoundRect(x+m,cy-m,size-2*m,2*m+2,3,White);label(c-5,cy-3,"+");break;
    case APP_SETTINGS:
        canvas.drawCircle(c,cy,m+2,White);canvas.drawCircle(c,cy,2,White);
        canvas.drawLine(c,cy-m-4,c,cy-m,White);canvas.drawLine(c,cy+m,c,cy+m+4,White);
        canvas.drawLine(c-m-4,cy,c-m,cy,White);canvas.drawLine(c+m,cy,c+m+4,cy,White);break;
    case APP_FRESTORE:case APP_FRESTORE_APPS:
        canvas.drawRect(x+m,cy-2,size-2*m,size/3,White);canvas.drawCircle(c,cy-3,m/2,White);break;
    case APP_CALC:
        canvas.drawRoundRect(c-m-2,y+m,2*m+4,size-2*m,2,White);
        canvas.drawLine(c-m,cy-2,c+m,cy-2,White);
        for(int i=-1;i<=1;++i){canvas.drawLine(c+i*3,cy+1,c+i*3,cy+4,White);}
        break;
    case APP_NOTE:
        canvas.drawRect(c-m,y+m,2*m,size-2*m,White);
        for(int i=-1;i<2;++i){canvas.drawLine(c-m+2,cy+i*3,c+m-2,cy+i*3,White);}
        break;
    case APP_TERMINAL:
        canvas.drawRoundRect(x+m,y+m,size-2*m,size-2*m,2,White);
        canvas.drawLine(c-m+2,cy-3,c-m+5,cy,White);canvas.drawLine(c-m+5,cy,c-m+2,cy+3,White);canvas.drawLine(c,cy+3,c+4,cy+3,White);break;
    case APP_SET_WIFI:
        for(int i=1;i<=3;++i){
            canvas.drawLine(c-i*3,cy+5-i*3,c,cy+3-i*3,White);
            canvas.drawLine(c,cy+3-i*3,c+i*3,cy+5-i*3,White);
        }break;
    case APP_CLOCK:canvas.drawCircle(c,cy,m+2,White);canvas.drawLine(c,cy,c,cy-m,White);canvas.drawLine(c,cy,c+3,cy+2,White);break;
    case APP_BROWSER:canvas.drawCircle(c,cy,m+2,White);canvas.drawLine(c-m,cy,c+m,cy,White);canvas.drawLine(c,cy-m,c,cy+m,White);break;
    case APP_CAMERA:canvas.drawRect(x+m,cy-m,size-2*m,m*2,White);canvas.drawCircle(c,cy,m/2,White);break;
    case APP_PAINT:canvas.drawLine(c-m,cy+m,c+m,cy-m,White);canvas.drawLine(c-m+1,cy+m,c+m+1,cy-m,White);break;
    default:label(c-3,cy-4,s.symbol);break;
    }
}
bool desktopCompose(const uint16_t *pixels,bool changed){
    const char *notice=installNoticeText();
    if(!dirty&&!statusDirty&&!changed&&notice==noticeShown)return false;
    dirty=statusDirty=false;noticeShown=notice;
    int w=layout.width,h=layout.height,t=layout.task();
    canvas.fillScreen(darkMode?fmui::rgb(0x18364c):fmui::rgb(0xaccbdd));
    canvas.fillTriangle(0,t/2,w,t/3,w,t,darkMode?fmui::rgb(0x204059):fmui::rgb(0x9abdd3));
    canvas.fillTriangle(0,t,w,t/2,w,t,darkMode?fmui::rgb(0x234966):fmui::rgb(0x92b7cf));
    canvas.fillRect(0,0,w,layout.status(),Dark);label(7,5,"Freslest OS");label(w-strlen(statusLine)*6-8,5,statusLine);
    int cap=layout.capacity(),base=selection/cap*cap;
    for(int n=0;n<cap && base+n<itemCount();++n){
        int i=base+n;Rect r=layout.icon(n);
        const auto &s=i<Count?shortcuts[i]:shortcuts[12];
        int ext=i-Count-int(installedOffset);
        if(i>=Count && (ext<0||ext>=int(installedCount)))continue;
        const char *name=i<Count?s.name:installedNames[ext];
        int size=layout.vga()?38:layout.width==320?23:32, x=r.x+(r.w-size)/2,y=r.y+3;
        if(i==selection&&!active())canvas.fillRoundRect(r.x+3,r.y+1,r.w-6,r.h-2,5,Blue);
        drawIcon(x,y,size,s);char title[20];snprintf(title,sizeof(title),"%.*s",(r.w-4)/6,name);
        label(r.x+(r.w-int(strlen(title))*1*6)/2,y+size+3,title,i==selection||darkMode?White:Dark);
    }
    label(8,t-14,"Next page >",darkMode?White:Dark);
    for(int i=0;i<count&&active();++i){
        auto &a=windows[i];if(a.minimized)continue;Rect r=a.box,c=layout.client(r);
        canvas.fillRoundRect(r.x,r.y,r.w,r.h,4,TH().panel);
        drawIcon(r.x+2,r.y+1,layout.vga()?19:16,a.shortcut<Count?shortcuts[a.shortcut]:shortcuts[12]);
        label(r.x+23,r.y+5,a.name,TH().text);label(r.x+r.w-39,r.y+4,"_");
        if(layout.vga())label(r.x+r.w-63,r.y+5,"[]");
        canvas.fillRoundRect(r.x+r.w-22,r.y+2,19,c.y-r.y-4,3,fmui::rgb(0xb34d51));label(r.x+r.w-15,r.y+5,"x");
        if(i!=count-1)continue;
        if(c.w==tft.width() && c.h==tft.height())canvas.pushImage(c.x,c.y,c.w,c.h,pixels);
        else{
            auto *out=static_cast<uint16_t*>(canvas.getBuffer());
            const int sw=tft.width(),sh=tft.height();
            for(int y=0;y<c.h;++y){auto *dst=out+(c.y+y)*w+c.x;const auto *src=pixels+y*sh/c.h*sw;
                if(sw==c.w)memcpy(dst,src,sw*2);else for(int x=0;x<c.w;++x)dst[x]=src[x*sw/c.w];}
        }
    }
    canvas.fillRect(0,t,w,h-t,Dark);label(4,t+7,"Home");
    for(int i=0;i<count;++i){int tw=layout.taskWidth(),x=36+i*tw;bool on=i==count-1&&active();
        canvas.fillRoundRect(x+1,t+2,tw-3,h-t-4,4,on?Blue:TH().panel);char name[20];
        drawIcon(x+3,t+3,16,windows[i].shortcut<Count?shortcuts[windows[i].shortcut]:shortcuts[12]);
        snprintf(name,sizeof(name),"%.*s",(tw-25)/6,windows[i].name);label(x+21,t+7,name,on||darkMode?White:Dark);
        if(i==taskSelection)canvas.drawRoundRect(x+1,t+2,tw-3,h-t-4,4,Accent);
        if(on)canvas.fillRect(x+3,h-3,tw-7,2,Accent);
    }
    if(notice||windowLimit||memoryLimit){canvas.fillRect(0,t-15,w,15,Dark);label(5,t-12,notice?notice:memoryLimit?"Insufficient PSRAM to suspend window.":"Close a window first.");}
    return true;
}

void desktopTerminalEnter() {
    terminalLength = 0; terminalLine[0] = 0;
    terminalRows=0;appendTerminal("Freslest OS");appendTerminal("Type help for commands.");
    usbInputTextMode(true);
    drawTerminal();
}
void desktopTerminalLoop() {
    if (bBack.pressed()) { backToMenu(); return; }
    bool changed = false;
    for (int c; (c = usbInputCharacter()) >= 0;) {
        if (c == 8 && terminalLength) --terminalLength;
        else if (c >= 32 && c < 127 && terminalLength + 1 < sizeof(terminalLine))
            terminalLine[terminalLength++] = char(c);
        terminalLine[terminalLength] = 0;
        changed = true;
    }
    if (bOk.pressed() || usbInputHit(tft.width()-68,tft.height()-61,60,26)) {
        snprintf(terminalReply,sizeof(terminalReply),"> %.31s",terminalLine);appendTerminal(terminalReply);
        if (!strcmp(terminalLine, "help")) strcpy(terminalReply, "help  info  usb  vga");
        else if (!strcmp(terminalLine, "info"))
            snprintf(terminalReply, sizeof(terminalReply), "Freslest OS %s / ESP32-S3", esp_app_get_description()->version);
        else if (!strcmp(terminalLine, "usb")) snprintf(terminalReply, sizeof(terminalReply), "%s", freslest_hid_status());
        else if (!strcmp(terminalLine, "vga")) {
            freslest_video_diagnostics(); strcpy(terminalReply, "VGA diagnostics sent to the serial port.");
        } else strcpy(terminalReply, "Unknown command. Type help.");
        appendTerminal(terminalReply);terminalLength = 0; terminalLine[0] = 0; changed = true;
    }
    if (changed) drawTerminal();
}
