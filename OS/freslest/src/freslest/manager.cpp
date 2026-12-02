#include "manager.h"
#include "apps.h"
#include "coreboost.h"
#include "desktop.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include <freslest_video.h>
#include <freslest_hid.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
constexpr uint16_t Bg=0x0863, Panel=0x10e5, Ink=0xef7d, Muted=0xa5b6;
constexpr uint16_t Green=0x47e9, Yellow=0xff42, Red=0xfaca, Focus=0x3b91;
enum class Page { Overview, Memory, Tasks };
Page page;
int focus, lastBars[4];
unsigned taskOffset, taskCount;
uint32_t refreshAt;
bool saveError;
char lines[14][70];
uint16_t lineColors[14];
int Y(int y) { return y*tft.height()/320; }
int half() { return tft.width()/2; }
void box(int x,int y,int w,int h,uint16_t bg) {
    tft.fillRect(x,y,w,h,bg); gfxDamage(x,y,w,h);
}
void label(int x,int y,const char *text,uint16_t color=Ink,int size=1) {
    tft.setTextSize(size); tft.setTextColor(color);
    tft.setCursor(x,y); tft.print(text);
    gfxDamage(x,y,strlen(text)*6*size,8*size);
}
void line(unsigned slot,int x,int y,int width,const char *text,uint16_t color=Ink) {
    const int capacity=std::min(int(sizeof(lines[slot])-1),width/6);
    if (!strncmp(lines[slot],text,capacity) && lineColors[slot]==color) return;
    snprintf(lines[slot],sizeof(lines[slot]),"%.*s",capacity,text); lineColors[slot]=color;
    box(x,y,width,9,Bg); label(x,y,lines[slot],color);
}
void clear() {
    tft.fillScreen(Bg); gfxDamage(0,0,tft.width(),tft.height());
    memset(lines,0,sizeof(lines));
    for (int &v:lastBars) v=-2;
}
void tile(int id,int x,int y,int w,int h,const char *text,bool checked=false) {
    const uint16_t background=id==focus?Focus:Panel;
    box(x,y,w,h,background);
    if (checked) box(x,y,3,h,Green);
    label(x+7,y+(h-8)/2,text,checked?Green:Ink);
}
bool hit(int x,int y,int w,int h) { return usbInputHit(x,y,w,h); }
bool control(int id,bool draw) {
    const int col=half(), w=tft.width();
    int x=8,y=0,width=col-14,height=0;
    const char *text="";
    bool checked=false;
    if (id<5) {
        static const char *const modes[]={"Eco Mode","Balanced Mode","Performance Mode","Game Boost Mode","Automatic Mode"};
        y=Y(151+19*id); height=Y(18); text=modes[id]; checked=int(boost::selected())==id;
    } else if (id<7) {
        x=col+3; y=Y(206+(id-5)*20); height=Y(18); text=id==5?"Memory details":"FreeRTOS tasks";
    } else {
        x=id==7?8:col+3; y=Y(279); width=id==7?col-14:w-x-8; height=Y(28);
        text=id==7?"3D TESTING":"BUTTON TESTER";
    }
    if (draw) tile(id,x,y,width,height,text,checked);
    return hit(x,y,width,height);
}
void title(const char *s) {
    label(8,Y(6),s,Ink,tft.width()==320?1:2);
    if (!desktopHasWindow()) {
        int x=tft.width()-24;
        box(x,0,24,Y(23),Panel); label(x+9,Y(7),"X");
    }
}
void bar(int index,int value) {
    if (lastBars[index]==value) return;
    lastBars[index]=value;
    const int x=8+(index%2)*half(), y=Y(55+(index/2)*32), w=half()-19;
    char text[16]="N/A";
    uint16_t color=value<0?Muted:value>=90?Red:value>=75?Yellow:Green;
    if (value>=0) snprintf(text,sizeof(text),"%d%%",value);
    box(x+w-28,y-10,30,9,Bg); label(x+w-28,y-10,text,color);
    box(x,y,w,Y(6),Panel);
    if (value>0) box(x,y,w*value/100,Y(6),color);
}
void overview() {
    clear(); title("FRESLEST COREBOOST");
    label(8,Y(29),"Background System Engine v1.0",Muted);
    const char *const names[]={"CPU CORE 0","CPU CORE 1","INTERNAL RAM","PSRAM"};
    for (int i=0;i<4;++i) label(8+(i%2)*half(),Y(55+(i/2)*32)-10,names[i]);
    label(8,Y(133),"PERFORMANCE MODE",Muted); label(half()+3,Y(133),"SYSTEM SERVICES",Muted);
    label(8,Y(259),"HARDWARE TESTING",Muted);
    for(int i=0;i<9;++i) control(i,true);
}
void refreshOverview(uint32_t now) {
    auto s=boost::sample();
    const bool live=boost::healthy(now), valid=live&&s.sequence;
    int usage[]={s.cpu[0],s.cpu[1],s.internal.percent(),s.external.percent()};
    for(int i=0;i<4;++i) bar(i,valid?usage[i]:-1);
    int badge=tft.width()-90;
    line(0,badge,Y(8),60,live?"[ ACTIVE ]":boost::active()?"[ GUARD ]":"[ OFF ]",live?Green:Yellow);
    char text[68];
    if (valid && s.heap.total) snprintf(text,sizeof(text),"CPU %u MHz   Free heap %u KiB",unsigned(getCpuFrequencyMhz()),unsigned(s.heap.free/1024));
    else snprintf(text,sizeof(text),"CPU %u MHz   Free heap --",unsigned(getCpuFrequencyMhz()));
    line(1,8,Y(100),tft.width()-16,text);
    const char *status=saveError?"Save failed":!boost::active()?"Offline":!live?"Service timeout/fault":
                       !s.sequence?"Sampling":s.critical?"Low memory/stack":"Normal";
    snprintf(text,sizeof(text),"Status %s   Profile %s",status,boost::name(boost::effective()));
    line(2,8,Y(115),tft.width()-16,text,saveError||s.critical?Red:Ink);
    int x=half()+3, w=half()-10;
    line(3,x,Y(153),w,freslest_video_output()==FRESLEST_DISPLAY_VGA?"VGA PRIORITY     ON":"VGA PRIORITY    LCD");
    line(4,x,Y(170),w,valid&&s.external.total?"MEMORY OPTIMIZATION  ON":"MEMORY OPTIMIZATION  --");
    line(5,x,Y(187),w,live?"SMART TASK MANAGEMENT  ON":"SMART TASK MANAGEMENT OFF");
}
void detailsBase() {
    clear(); title(page==Page::Memory?"MEMORY DETAILS":"FREERTOS TASKS");
    tile(-1,8,Y(279),half()-14,Y(28),"Back to Manager");
    if (page==Page::Tasks) {
        tile(-1,half()+3,Y(279),half()-12,Y(28),"Refresh (OK)");
        label(8,Y(250),"UP/DOWN or wheel to scroll",Muted);
        label(8,Y(267),"Free stack in bytes, runtime in ms",Muted);
    }
}
void memory() {
    const auto s=boost::sample();
    if (!s.heap.total||!boost::healthy(millis())) {
        if (strcmp(lines[0],"Telemetry unavailable")) {
            detailsBase();
            line(0,8,Y(36),tft.width()-16,"Telemetry unavailable",Yellow);
        }
        return;
    }
    const char *names[]={"INTERNAL RAM","EXTERNAL PSRAM","ALL 8-BIT HEAPS"};
    const boost::Pool pools[]={s.internal,s.external,s.heap};
    char text[68]; int width=tft.width()-16;
    for(int i=0;i<3;++i){
        const auto &p=pools[i]; int y=36+i*60;
        line(i*3,8,Y(y),width,names[i],Green);
        snprintf(text,sizeof(text),"Used %u   Free %u   Total %u KiB",unsigned(p.used()/1024),unsigned(p.free/1024),unsigned(p.total/1024));
        line(i*3+1,8,Y(y+16),width,text);
        if (p.free) snprintf(text,sizeof(text),"Largest %uK  Min %uK  Fragmentation %d%%",unsigned(p.largest/1024),unsigned(p.minimum/1024),p.fragmentation());
        else snprintf(text,sizeof(text),"Largest 0K   Min %uK  Fragmentation N/A",unsigned(p.minimum/1024));
        line(i*3+2,8,Y(y+32),width,text,Muted);
    }
    snprintf(text,sizeof(text),"CoreBoost CPU %u us / %u us",unsigned(s.serviceUs),unsigned(s.windowUs));
    line(9,8,Y(222),width,text);
    snprintf(text,sizeof(text),"Stack %u B allocated / %u B min free",boost::ServiceStack,unsigned(s.stackFree));
    line(10,8,Y(240),width,text);
}
void tasks(bool refresh) {
    if (refresh) { taskCount=boost::captureTasks(); taskOffset=0; }
    char text[66];
    snprintf(text,sizeof(text),"%u tasks   ID / name / state / core / priority",taskCount);
    line(0,8,Y(34),tft.width()-16,taskCount?text:"Task snapshot unavailable",Muted);
    for(unsigned i=0;i<6;++i){
        text[0]=0;
        if(taskOffset+i<taskCount){
            auto t=boost::task(taskOffset+i);
            char core=t.affinity<0?'*':char('0'+t.affinity);
            snprintf(text,sizeof(text),"#%u %-9s %-5s %c  P%u  %uB  %llums",t.id,t.label,t.state,core,t.priority,t.stackBytes,(unsigned long long)(t.runtimeUs/1000));
        }
        line(i+1,8,Y(60+i*30),tft.width()-16,text);
    }
}
void switchPage(Page next) {
    boost::releaseTasks(); page=next;
    if(page==Page::Overview){overview();refreshOverview(millis());}
    else {detailsBase(); if(page==Page::Tasks)tasks(true);else memory();}
}
void activate() {
    if(focus<5){
        saveError=!settingsSetBoostMode(static_cast<uint8_t>(focus));
        for(int i=0;i<5;++i)control(i,true);
        refreshOverview(millis());
    } else if(focus==5||focus==6) switchPage(focus==5?Page::Memory:Page::Tasks);
    else enterApp(focus==7?APP_TEST_3D:APP_TEST_BUTTONS);
}
bool wasBack;
uint32_t backAt;
int previousInputs[17];
}
void managerEnter() {
    focus=int(boost::selected()); saveError=false; refreshAt=millis();
    switchPage(Page::Overview);
}
void managerExit() { boost::releaseTasks(); }
void managerLoop(uint32_t now) {
    if(bBack.pressed()||(!desktopHasWindow() && hit(tft.width()-24,0,24,Y(23)))) {
        if(page==Page::Overview)backToMenu();else switchPage(Page::Overview); return;
    }
    if(page!=Page::Overview){
        if(hit(8,Y(279),half()-14,Y(28))){switchPage(Page::Overview);return;}
        if(page==Page::Tasks){
            if(bOk.pressed()||hit(half()+3,Y(279),half()-12,Y(28)))tasks(true);
            else if((bDown.pressed()||usbPointer.wheel<0)&&taskOffset+6<taskCount){++taskOffset;tasks(false);}
            else if((bUp.pressed()||usbPointer.wheel>0)&&taskOffset){--taskOffset;tasks(false);}
        }
    }else{
        int move=bDown.pressed()||bRight.pressed()||usbPointer.wheel<0?1:
                 bUp.pressed()||bLeft.pressed()||usbPointer.wheel>0?-1:0;
        int old=focus;
        if(move)focus=(focus+move+9)%9;
        bool choose=bOk.pressed();
        if(usbPointer.click)for(int i=0;i<9;++i)if(control(i,false)){focus=i;choose=true;break;}
        if(focus!=old){control(old,true);control(focus,true);}
        if(choose){activate();return;}
    }
    if(now-refreshAt>=1000){refreshAt=now;if(page==Page::Overview)refreshOverview(now);else if(page==Page::Memory)memory();}
}
void buttonTesterEnter() {
    clear(); title("BUTTON TESTER");
    label(8,Y(39),"PHYSICAL GPIO",Muted); label(8,Y(117),"HID KEYBOARD / MOUSE",Muted);
    std::fill_n(previousInputs,17,-1);
    wasBack=false;
    tile(-1,8,Y(279),half()-14,Y(28),"Back to Manager");
    label(half(),Y(288),"Hold ESC/BACK to exit",Muted);
}
void buttonTesterLoop(uint32_t now) {
    if(hit(8,Y(279),half()-14,Y(28))||(!desktopHasWindow()&&hit(tft.width()-24,0,24,Y(23)))){
        enterApp(APP_MANAGER);return;
    }
    if(bBack.down()){
        if(!wasBack) backAt=now;
        else if(now-backAt>=700){enterApp(APP_MANAGER);return;}
    }
    wasBack=bBack.down();
    const unsigned physical=inputPhysicalHeld();
    freslest_hid_snapshot_t hid{}; usbInputPeek(hid);
    const unsigned keys[]={0x52,0x51,0x50,0x4f,0x28,0x29,0x2c};
    const char *names[]={"UP","DOWN","LEFT","RIGHT","OK","BACK","FIRE","UP","DOWN","LEFT","RIGHT","ENTER","ESC","SPACE","MOUSE L","MOUSE R","MIDDLE"};
    const int width=(tft.width()-16)/4;
    for(int i=0;i<17;++i){
        int value=i<7?int((physical>>i)&1):i<14?(hid.keyboards?int(freslest_hid_key(hid.keys,keys[i-7])):2):
                  hid.mice?int((hid.mouse_buttons>>(i-14))&1):2;
        if(previousInputs[i]==value)continue;
        previousInputs[i]=value;
        int n=i<7?i:i-7, x=8+(n%4)*width,y=Y((i<7?55:135)+(n/4)*27);
        box(x,y,width-3,Y(23),value==1?Green:Panel);
        label(x+4,y+(Y(23)-8)/2,names[i],value==2?Muted:value==1?Bg:Ink);
    }
    char text[54];
    snprintf(text,sizeof(text),"Keyboards %u   Mice %u   USB interfaces %u",hid.keyboards,hid.mice,hid.usb_interfaces);
    line(0,8,Y(226),tft.width()-16,text);
    int usage=255;
    while(usage>=0&&!freslest_hid_key(hid.keys,usage))--usage;
    if(usage>=0)snprintf(text,sizeof(text),"Held HID usage 0x%02X",usage);else strcpy(text,"Held HID usage --");
    line(1,8,Y(246),tft.width()-16,text,Muted);
}
