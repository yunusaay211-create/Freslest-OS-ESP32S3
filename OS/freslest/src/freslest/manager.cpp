#include "flash_capacity.h"
#include "system_labels.h"
#include "desktop.h"
#include "manager.h"
#include "apps.h"
#include "coreboost.h"
#include "frestore.h"
#include "party_storage.h"
#include "storage_io.h"
#include "storage_stats.h"
#include "party_link.h"
#include <esp_timer.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include "../../gfx.h"
#include "fmui_controls.h"
#include "../../input.h"
#include "../../usb_input.h"
#include <freslest_video.h>
#include <freslest_hid.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
constexpr uint16_t Red=0xfaca;
uint16_t good(){return darkMode?0x47e9:0x034a;}
uint16_t warning(){return darkMode?0xff42:0x9300;}
enum class Page { Dashboard, Overview, Memory, History, Tasks, CpuTest, RamTest, Storage };
struct Change { const char *name; AppHeap bytes; };
Change lastOpen{}, lastClose{};
Page page;
int focus, lastBars[4];
unsigned taskOffset, taskCount;
uint32_t refreshAt;
bool saveError;
EXT_RAM_BSS_ATTR char lines[14][70];
uint16_t lineColors[14];
int Y(int y) { return y*desktopContentHeight(tft.height())/320; }
int half() { return tft.width()/2; }
void box(int x,int y,int w,int h,uint16_t bg) {
    tft.fillRect(x,y,w,h,bg); gfxDamage(x,y,w,h);
}
void label(int x,int y,const char *text,uint16_t color=TH().text,int size=1) {
    const int h=size==2?14:10;
    const fmui::Rect r{x,y,tft.width()-x,h};
    if(size==2)fmui::label(r,uiLabel(text),color,TH().bg);
    else fmui::mono(r,uiLabel(text),color,TH().bg);
    gfxDamage(x,y,r.w,h);
}
void key(int x,int y,int w,int h,const char *text,uint16_t foreground,uint16_t background){
    fmui::panel({x,y,w,h},background);
    if(h>=14)fmui::label({x+4,y,w-8,h},uiLabel(text),foreground,background,fmui::Center);
    else fmui::mono({x+5,y,w-10,h},uiLabel(text),foreground,background);
    gfxDamage(x,y,w,h);
}
void line(unsigned slot,int x,int y,int width,const char *text,uint16_t color=TH().text) {
    const int capacity=std::min(int(sizeof(lines[slot])-1),width/6);
    text=uiLabel(text);
    int bytes=uiPrefix(text,capacity,sizeof(lines[slot])-1);
    if (!strncmp(lines[slot],text,bytes) && !lines[slot][bytes] && lineColors[slot]==color) return;
    snprintf(lines[slot],sizeof(lines[slot]),"%.*s",bytes,text); lineColors[slot]=color;
    const bool metric=page==Page::Dashboard && slot<3;
    const int height=metric?14:10;
    const uint16_t bg=metric?TH().panel:TH().bg;
    box(x,y,width,height,bg);
    if(metric)fmui::label({x,y,width,height},lines[slot],color,bg);
    else fmui::mono({x,y,width,height},lines[slot],color,bg);
}
void clear() {
    tft.fillScreen(TH().bg); gfxDamage(0,0,tft.width(),tft.height());
    memset(lines,0,sizeof(lines));
    for (int &v:lastBars) v=-2;
}
void tile(int id,int x,int y,int w,int h,const char *text,bool checked=false) {
    key(x,y,w,h,text,checked?good():TH().text,id==focus?TH().selbg:TH().panel);
    if (checked) box(x,y+2,3,h-4,good());
}
bool hit(int x,int y,int w,int h) { return usbInputHit(x,y,w,h); }
bool control(int id,bool draw) {
    const int col=half(), w=tft.width();
    int x=8,y=0,width=col-14,height=0;
    const char *text="";
    bool checked=false;
    if (id<5) {
        static const char *const modes[]={"Eco Mode","Balanced Mode","Performance Mode","Game Boost Mode","Automatic Mode"};
        y=Y(154+19*id); height=Y(18); text=modes[id]; checked=int(boost::selected())==id;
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
    label(8,Y(3),s,TH().text,2);
    if (!desktopHasWindow()) {
        int x=tft.width()-24;
        key(x,0,24,Y(23),"X",TH().text,TH().panel);
    }
}
void bar(int index,int value) {
    if (lastBars[index]==value) return;
    lastBars[index]=value;
    const int x=8+(index%2)*half(), y=Y(55+(index/2)*32), w=half()-19;
    char text[16]="N/A";
    uint16_t color=value<0?TH().dim:value>=90?Red:value>=75?warning():good();
    if (value>=0) snprintf(text,sizeof(text),"%d%%",value);
    box(x+w-28,y-10,30,10,TH().bg); label(x+w-28,y-10,text,color);
    box(x,y,w,Y(6),TH().panel);
    if (value>0) box(x,y,w*value/100,Y(6),color);
}
void overview() {
    clear(); title("FRESLEST COREBOOST");
    if(desktopContentHeight(tft.height())>=240)label(8,Y(27),uiLabel("Background System Engine v1.0"),TH().dim);
    const char *const names[]={"CPU CORE 0","CPU CORE 1","INTERNAL RAM","PSRAM"};
    for (int i=0;i<4;++i) label(8+(i%2)*half(),Y(55+(i/2)*32)-10,names[i]);
    label(8,Y(136),uiLabel("PERFORMANCE MODE"),TH().dim); label(half()+3,Y(136),uiLabel("SYSTEM SERVICES"),TH().dim);
    label(8,Y(259),uiLabel("HARDWARE TESTING"),TH().dim);
    for(int i=0;i<9;++i) control(i,true);
}
void refreshOverview(uint32_t now) {
    auto s=boost::sample();
    const bool live=boost::healthy(now), valid=live&&s.sequence;
    int usage[]={s.cpu[0],s.cpu[1],s.internal.percent(),s.external.percent()};
    for(int i=0;i<4;++i) bar(i,valid?usage[i]:-1);
    int badge=tft.width()-90;
    line(0,badge,Y(8),60,live?"[ ACTIVE ]":boost::active()?"[ GUARD ]":"[ OFF ]",live?good():warning());
    char text[68];
    if (valid && s.heap.total) snprintf(text,sizeof(text),uiLabel("CPU %u MHz   Free heap %u KiB"),unsigned(getCpuFrequencyMhz()),unsigned(s.heap.free/1024));
    else snprintf(text,sizeof(text),"CPU %u MHz   Free heap --",unsigned(getCpuFrequencyMhz()));
    line(1,8,Y(100),tft.width()-16,text);
    const char *status=saveError?"Save failed":!boost::active()?"Offline":!live?"Service timeout/fault":
                       !s.sequence?"Sampling":s.critical?"Low memory/stack":"Normal";
    snprintf(text,sizeof(text),uiLabel("Status %s   Profile %s"),uiLabel(status),boost::name(boost::effective()));
    line(2,8,Y(118),tft.width()-16,text,saveError||s.critical?Red:TH().text);
    int x=half()+3, w=half()-10;
    line(3,x,Y(151),w,freslest_video_output()==FRESLEST_DISPLAY_VGA?"VGA PRIORITY     ON":"VGA PRIORITY    LCD");
    line(4,x,Y(169),w,valid&&s.external.total?"MEMORY OPTIMIZATION  ON":"MEMORY OPTIMIZATION  --");
    line(5,x,Y(187),w,live?"SMART TASK MANAGEMENT  ON":"SMART TASK MANAGEMENT OFF");
}
void detailsBase() {
    clear(); title(page==Page::Memory?"MEMORY DETAILS":page==Page::History?"RAM MONITOR":"FREERTOS TASKS");
    if (page==Page::Memory || page==Page::History)
        tile(-1,half()+3,Y(279),half()-12,Y(28),page==Page::Memory?"History (OK)":"Live (OK)");
    tile(-1,8,Y(279),half()-14,Y(28),"Back to Manager");
    if (page==Page::Tasks) {
        tile(-1,half()+3,Y(279),half()-12,Y(28),"Refresh (OK)");
        label(8,Y(241),uiLabel("UP/DOWN or wheel to scroll"),TH().dim);
        label(8,Y(259),uiLabel("Free stack in bytes, runtime in ms"),TH().dim);
    }
}
void memory() {
    const auto s=boost::sample();
    if (!s.heap.total||!boost::healthy(millis())) {
        if (strcmp(lines[0],"Telemetry unavailable")) {
            detailsBase();
            line(0,8,Y(36),tft.width()-16,"Telemetry unavailable",warning());
        }
        return;
    }
    const char *names[]={"INTERNAL RAM","EXTERNAL PSRAM","ALL 8-BIT HEAPS"};
    const boost::Pool pools[]={s.internal,s.external,s.heap};
    char text[68]; int width=tft.width()-16;
    for(int i=0;i<3;++i){
        const auto &p=pools[i]; int y=36+i*60;
        line(i*3,8,Y(y),width,names[i],good());
        snprintf(text,sizeof(text),uiLabel("Used %u   Free %u   Total %u KiB"),unsigned(p.used()/1024),unsigned(p.free/1024),unsigned(p.total/1024));
        line(i*3+1,8,Y(y+18),width,text);
        if (p.free) snprintf(text,sizeof(text),"Largest %uK  Min %uK  Fragmentation %d%%",unsigned(p.largest/1024),unsigned(p.minimum/1024),p.fragmentation());
        else snprintf(text,sizeof(text),"Largest 0K   Min %uK  Fragmentation N/A",unsigned(p.minimum/1024));
        line(i*3+2,8,Y(y+36),width,text,TH().dim);
    }
    snprintf(text,sizeof(text),"CoreBoost CPU %u us / %u us",unsigned(s.serviceUs),unsigned(s.windowUs));
    line(9,8,Y(222),width,text);
    snprintf(text,sizeof(text),"Stack %u B allocated / %u B min free",boost::ServiceStack,unsigned(s.stackFree));
    line(10,8,Y(240),width,text);
}
void history() {
    const int w=tft.width()-16;
    char text[68];
    const unsigned minutes=unsigned(esp_timer_get_time()/60000000ULL);
    snprintf(text,sizeof(text),"Uptime %uh %02um    Free change (bytes)",minutes/60,minutes%60);
    line(0,8,Y(34),w,text,good());
    const Change *changes[]={&lastOpen,&lastClose};
    for(int i=0;i<2;++i){
        const auto &c=*changes[i];
        if(c.name)snprintf(text,sizeof(text),"%-5s %-14s I%+d P%+d",i?"Close":"Open",c.name,int(c.bytes.internal),int(c.bytes.external));
        else snprintf(text,sizeof(text),"%s  --",i?"Close":"Open");
        line(i+1,8,Y(57+i*21),w,text);
    }
    line(3,8,Y(106),w,"KiB     Free / Min / Largest",TH().dim);
    line(4,8,Y(126),w,"       Internal             PSRAM",TH().dim);
    for(unsigned i=0;i<boost::checkpointCount;++i){
        const auto c=boost::memoryCheckpoint(i);
        const unsigned hour=boost::checkpointHours[i];
        const auto &a=c.internalKiB, &b=c.externalKiB;
        if(c.minute)snprintf(text,sizeof(text),"%2uh  %4u/%4u/%4u    %4u/%4u/%4u",hour,
            a.free,a.minimum,a.largest,b.free,b.minimum,b.largest);
        else snprintf(text,sizeof(text),"%2uh  %s",hour,minutes>hour*60?"No sample":"Pending");
        line(5+i,8,Y(150+i*24),w,text);
    }
    line(8,8,Y(241),w,"I = Internal   P = PSRAM",TH().dim);
}
void tasks(bool refresh) {
    if (refresh) { taskCount=boost::captureTasks(); taskOffset=0; }
    char text[66];
    snprintf(text,sizeof(text),uiLabel("%u tasks   ID / name / state / core / priority"),taskCount);
    line(0,8,Y(34),tft.width()-16,taskCount?text:"Task snapshot unavailable",TH().dim);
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
int dashboardFocus=0;
uint8_t *testBuffer=nullptr;
unsigned testStep=0;
uint64_t testUs=0;
volatile uint32_t checksum=1;
const char *testResult="";
void releaseTest(){heap_caps_free(testBuffer);testBuffer=nullptr;}
void dashboardButton(int id,bool draw,bool &pressed){
    const char *buttons[]={boost::enabledProfile()?"CoreBoost   On":"CoreBoost   Off","CPU Test","RAM Test","System Info","Profiles and diagnostics","Storage Manager"};
    int x=8,y=Y(174),w=tft.width()-16,h=Y(27);
    if(id>=1 && id<=3){w=(tft.width()-20)/3;x+= (id-1)*(w+2);y=Y(211);}
    if(id>=4){w=(tft.width()-18)/2;x+= (id-4)*(w+2);y=Y(248);}
    if(draw){
        fmui::button({x,y,w,h},uiLabel(buttons[id]),id==dashboardFocus);
        if(id==0 && boost::active())box(x+6,y+4,3,h-8,good());
        gfxDamage(x,y,w,h);
    }
    else if(hit(x,y,w,h))pressed=true;
}
void dashboard(uint32_t now,bool full){
    if(full){
        clear();title("Freslest CoreBoost");label(8,Y(31),"ESP32-S3 N16R8",TH().dim);
        const char *names[]={"CPU","PSRAM","FLASH"};
        for(int i=0;i<3;++i){int w=(tft.width()-20)/3,x=8+i*(w+2);fmui::panel({x,Y(51),w,Y(63)},TH().panel);
            fmui::mono({x+4,Y(58),w-8,10},names[i],TH().dim,TH().panel);
        }
        for(int i=0;i<6;++i){bool unused=false;dashboardButton(i,true,unused);}
    }
    char msg[68];const unsigned mhz=getCpuFrequencyMhz();
    int w=(tft.width()-20)/3;
    snprintf(msg,sizeof(msg),"%u MHz",mhz);line(0,12,Y(81),w-8,msg);
    auto sample=boost::sample();
    if(sample.external.total)snprintf(msg,sizeof(msg),uiLabel("%u KiB free"),unsigned(sample.external.free/1024));
    else snprintf(msg,sizeof(msg),uiLabel("%u KiB free"),unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)/1024));
    line(1,12+w+2,Y(81),w-8,msg);
    if(uint32_t bytes=systemFlashBytes())snprintf(msg,sizeof(msg),"%u MiB flash",unsigned(bytes>>20));
    else strcpy(msg,"Flash N/A");
    line(2,12+2*(w+2),Y(81),w-8,msg);
    auto v=fres3Volume(0);
    if(v.mounted && !v.total)strcpy(msg,uiLabel("Space unknown"));
    else if(v.mounted)snprintf(msg,sizeof(msg),uiLabel("Internal files: %llu KiB free of %llu"),(unsigned long long)(v.free/1024),(unsigned long long)(v.total/1024));
    else strcpy(msg,"Internal volume unavailable");
    line(3,8,Y(126),tft.width()-16,msg);
    snprintf(msg,sizeof(msg),uiLabel("Uptime %lu s   Profile %s"),(unsigned long)(now/1000),boost::name(boost::effective()));line(4,8,Y(146),tft.width()-16,msg);
    snprintf(msg,sizeof(msg),"%s  %u%%",fres3Activity(),fres3Progress());line(5,8,Y(287),tft.width()-16,saveError?"Could not save CoreBoost setting":msg);
}
unsigned volume=0,volumeOffset=0,volumeCount=0;
constexpr unsigned VolumeRows=4;
const char *const volumes[]={"Internal","SD Card","USB"};
bool diagnostics=false;
const char *storageHint=nullptr;
void storageDetails(){
    auto sd=freslestSdInfo();
    auto usb=usbStorageInfo();
    auto io=storage::counters(volume);
    const bool card=volume==1;
    const bool busy=card?(sd.users||sd.probing):volume?usb.busy:io.open;
    char text[84];
    snprintf(text,sizeof(text),"%s  g%lu  %s  open %u",storage::path(volume),
        (unsigned long)(card?sd.generation:volume?usb.revision:1),busy?"BUSY":"",io.open);
    label(8,Y(120),text,TH().accent);
    if(card)snprintf(text,sizeof(text),"SPI %u kHz   leases %u",unsigned(sd.clockHz/1000),sd.users);
    else if(volume)snprintf(text,sizeof(text),"MSC %04x:%04x   LUN 0",usb.vendor,usb.product);
    else strcpy(text,"LittleFS");
    label(8,Y(140),text);
    snprintf(text,sizeof(text),"I/O KiB   R %llu   W %llu",(unsigned long long)(io.read>>10),(unsigned long long)(io.written>>10));
    label(8,Y(160),text);
    snprintf(text,sizeof(text),"Error %d   retries %u",card?sd.error:volume?usb.error:0,card?sd.retries:volume?unsigned(usb.retries):0);
    label(8,Y(180),text);
    label(8,Y(200),storageHint?storageHint:card?sd.message:volume?usb.message:freslestStorageStatus(),TH().dim);
    tile(-1,8,Y(234),half()-14,Y(28),"OK Rescan");
    if(volume)tile(-1,half()+3,Y(234),half()-12,Y(28),"UP Eject");
}
void storagePage(){
    clear();title("Storage Manager");
    int w=(tft.width()-16)/3;
    for(unsigned i=0;i<3;++i){int x=8+i*w;key(x,Y(38),w-2,Y(28),volumes[i],TH().text,volume==i?TH().selbg:TH().panel);}
    auto v=fres3Snapshot(volume);char text[80];
    if(volume==0){
        if(uint32_t bytes=systemFlashBytes())snprintf(text,sizeof(text),uiLabel("Physical flash: %u MiB"),unsigned(bytes>>20));
        else strcpy(text,"Physical flash: unavailable");
    }
    else snprintf(text,sizeof(text),"%s: %s",uiLabel(volumes[volume]),uiLabel(v.readOnly?"Read only":v.mounted?"Mounted":"Unavailable"));
    label(8,Y(78),text,v.mounted?good():TH().dim);
    if(v.mounted&&!v.total)label(8,Y(98),uiLabel("Space unknown"),TH().dim);
    else if(v.mounted){
        snprintf(text,sizeof(text),uiLabel("Files: %llu KiB free of %llu KiB"),(unsigned long long)(v.free/1024),(unsigned long long)(v.total/1024));label(8,Y(98),text);
    }else if(volume==0)label(8,Y(98),uiLabel("File storage unavailable"),TH().dim);
    tile(-1,8,Y(279),half()-14,Y(28),uiLabel("Back"));
    if(diagnostics){
        storageDetails();
        tile(-1,half()+3,Y(279),half()-12,Y(28),"FIRE Apps");
        return;
    }
    snprintf(text,sizeof(text),"Fres3Party: %.28s",fres3Connection());label(8,Y(119),text);
    snprintf(text,sizeof(text),"%.30s   %u%%",fres3Activity(),fres3Progress());label(8,Y(138),text,TH().dim);
    party::Item items[VolumeRows+1]{};
    volumeCount=v.mounted?party::volumePage(volume,volumeOffset,items,VolumeRows+1):0;
    if(!volumeCount && volumeOffset){volumeOffset=0;storagePage();return;}
    label(8,Y(162),uiLabel("Installed applications"),TH().dim);
    for(unsigned n=0;n<std::min(volumeCount,VolumeRows);++n){
        snprintf(text,sizeof(text),"%.32s  v%u",items[n].name,unsigned(items[n].where.version));label(8,Y(181+n*18),text);
    }
    if(!volumeCount)label(8,Y(181),v.mounted?"No verified apps":"Storage unavailable",TH().dim);
    if(volumeCount>VolumeRows || volumeOffset)tile(-1,8,Y(257),half()-14,Y(20),"Next apps");
    tile(-1,half()+3,Y(279),half()-12,Y(28),"FIRE Diagnostics");
}
void beginTest(Page target){
    releaseTest();page=target;testStep=0;testUs=0;checksum=1;testResult="";
    if(page==Page::RamTest){
        testBuffer=static_cast<uint8_t*>(heap_caps_calloc(1,8192,MALLOC_CAP_8BIT));
        if(!testBuffer)testResult="Not enough free memory";
    }
    clear();title(target==Page::RamTest?"RAM Test":"CPU Test");
    label(8,Y(75),target==Page::RamTest?"Private 8 KiB pattern check":"Integer workload, measured execution time",TH().dim);
    tile(-1,8,Y(279),half()-14,Y(28),"Cancel / Back");
}
void runTest(){
    if(!*testResult){
        uint64_t start=esp_timer_get_time();
        if(page==Page::CpuTest){for(unsigned n=0;n<1024;++n)checksum=checksum*1664525u+1013904223u;}
        else{
            unsigned off=(testStep%16)*512;
            for(unsigned i=off;i<off+512;++i){
                uint8_t value=uint8_t(i^(i>>8));
                if(testStep<16)testBuffer[i]=value;
                else if(testBuffer[i]!=value){testResult="Pattern verification failed";break;}
            }
        }
        testUs+=esp_timer_get_time()-start;
        if(++testStep==32 && !*testResult)testResult=page==Page::CpuTest?"CPU workload complete":"All 8192 bytes verified";
        if(*testResult)releaseTest();
    }
    char msg[65];snprintf(msg,sizeof(msg),"%u / 32 slices   %llu us",testStep,(unsigned long long)testUs);
    line(0,8,Y(128),tft.width()-16,msg);line(1,8,Y(166),tft.width()-16,*testResult?testResult:"Running");
}
void switchPage(Page next) {
    releaseTest();boost::releaseTasks(); page=next;
    if(page==Page::Dashboard){dashboard(millis(),true);}
    else if(page==Page::Overview){overview();refreshOverview(millis());}
    else {detailsBase(); if(page==Page::Tasks)tasks(true);else if(page==Page::History)history();else memory();}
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
AppHeap managerFreeHeap() {
    return {int32_t(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            int32_t(heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))};
}
void managerRecordHeap(const char *name, bool opening, AppHeap before) {
    // appName returns static strings. These measurements are system-wide,
    // including work performed concurrently by background services.
    const AppHeap after=managerFreeHeap();
    (opening?lastOpen:lastClose)={name,{after.internal-before.internal,after.external-before.external}};
}
void managerEnter() {
    focus=int(boost::selected()); saveError=false; refreshAt=millis();
    dashboardFocus=0;switchPage(Page::Dashboard);
}
void managerExit() { releaseTest();boost::releaseTasks(); }
void managerLoop(uint32_t now) {
    if(bBack.pressed()||(!desktopHasWindow() && hit(tft.width()-24,0,24,Y(23)))) {
        if(page==Page::Dashboard)backToMenu();else switchPage(page==Page::Tasks||page==Page::Memory||page==Page::History?Page::Overview:Page::Dashboard); return;
    }
    if(page==Page::Dashboard){
        int d=bDown.pressed()||bRight.pressed()?1:bUp.pressed()||bLeft.pressed()?-1:0;
        bool choose=bOk.pressed();
        if(d){dashboardFocus=(dashboardFocus+d+6)%6;dashboard(now,true);}
        for(int i=0;i<6;++i){bool press=false;dashboardButton(i,false,press);if(press){dashboardFocus=i;choose=true;break;}}
        if(choose){
            switch(dashboardFocus){
            case 0:saveError=!settingsSetBoostEnabled(!boost::enabledProfile());dashboard(now,true);break;
            case 1:beginTest(Page::CpuTest);break;
            case 2:beginTest(Page::RamTest);break;
            case 3:enterApp(APP_SYSINFO);break;
            case 4:switchPage(Page::Overview);break;
            case 5:page=Page::Storage;volume=volumeOffset=0;diagnostics=false;storageHint=nullptr;
                partyRefreshRegistry();storagePage();break;
            }
        }else if(now-refreshAt>=1000){refreshAt=now;dashboard(now,false);}
        return;
    }
    if(page==Page::Storage){
        if(hit(8,Y(279),half()-14,Y(28))){switchPage(Page::Dashboard);return;}
        bool redraw=false;
        if(bLeft.pressed()||bRight.pressed()){volume=(volume+(bLeft.pressed()?2:1))%3;volumeOffset=0;redraw=true;}
        int w=(tft.width()-16)/3;
        for(unsigned i=0;i<3;++i)if(hit(8+i*w,Y(38),w-2,Y(28))){volume=i;volumeOffset=0;redraw=true;}
        if(bFire.pressed()||hit(half()+3,Y(279),half()-12,Y(28))){
            diagnostics=!diagnostics;redraw=true;
        }
        if(redraw)storageHint=nullptr;
        if(diagnostics){
            if(bOk.pressed()||hit(8,Y(234),half()-14,Y(28))){
                bool ok=!volume || (volume==1?freslestSdRetry():
                    usbStorageInfo().state==UsbStorageState::Ready || usbStorageRetry());
                storageHint=ok?nullptr:"Storage busy. Retry.";
                if(ok)partyRefreshRegistry();
                redraw=true;
            }
            if(volume && (bUp.pressed()||hit(half()+3,Y(234),half()-12,Y(28)))){
                bool ok=volume==1?freslestSdEject():usbStorageEject();
                storageHint=ok?nullptr:"Storage busy. Retry.";redraw=true;
            }
        }else{
            if(bDown.pressed()||bOk.pressed()||hit(8,Y(257),half()-14,Y(20))){
                volumeOffset=volumeCount>VolumeRows?volumeOffset+VolumeRows:0;redraw=true;
            }
            if(bUp.pressed()){volumeOffset=volumeOffset>=VolumeRows?volumeOffset-VolumeRows:0;redraw=true;}
        }
        if(redraw||now-refreshAt>=2000){refreshAt=now;storagePage();}
        return;
    }
    if(page==Page::CpuTest||page==Page::RamTest){
        if(hit(8,Y(279),half()-14,Y(28)))switchPage(Page::Dashboard);else runTest();
        return;
    }
    if(page!=Page::Overview){
        if(hit(8,Y(279),half()-14,Y(28))){switchPage(Page::Overview);return;}
        if((page==Page::Memory||page==Page::History) && (bOk.pressed()||hit(half()+3,Y(279),half()-12,Y(28)))){
            switchPage(page==Page::Memory?Page::History:Page::Memory);return;
        }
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
    if(now-refreshAt>=1000){refreshAt=now;if(page==Page::Overview)refreshOverview(now);else if(page==Page::Memory)memory();else if(page==Page::History)history();}
}
void buttonTesterEnter() {
    clear(); title("BUTTON TESTER");
    label(8,Y(36),"PHYSICAL GPIO",TH().dim); label(8,Y(117),"HID KEYBOARD / MOUSE",TH().dim);
    std::fill_n(previousInputs,17,-1);
    wasBack=false;
    tile(-1,8,Y(279),half()-14,Y(28),"Back to Manager");
    label(half(),Y(288),"Hold ESC/BACK to exit",TH().dim);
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
        key(x,y,width-3,Y(23),names[i],value==2?TH().dim:value==1?TH().bg:TH().text,value==1?good():TH().panel);
    }
    char text[54];
    snprintf(text,sizeof(text),"Keyboards %u   Mice %u   USB interfaces %u",hid.keyboards,hid.mice,hid.usb_interfaces);
    line(0,8,Y(226),tft.width()-16,text);
    int usage=255;
    while(usage>=0&&!freslest_hid_key(hid.keys,usage))--usage;
    if(usage>=0)snprintf(text,sizeof(text),"Held HID usage 0x%02X",usage);else strcpy(text,"Held HID usage --");
    line(1,8,Y(246),tft.width()-16,text,TH().dim);
}
