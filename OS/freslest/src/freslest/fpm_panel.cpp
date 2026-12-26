#include "fpm_panel.h"
#include "fpm2.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "apps.h"
#include "fmui_controls.h"
#include "party_storage.h"
#include <esp_attr.h>
#include <strings.h>

namespace fpm {
EXT_RAM_BSS_ATTR Panel files,store;
bool packageName(const char *name){
    auto dot=strrchr(name,'.');
    return dot && !strcasecmp(dot,".fpm");
}
void Panel::release(){
    free(native);native=nullptr;image.size=0;
}
bool Panel::read(const char *path){
    return fpm2::readLocal(image,path,&native);
}
void Panel::open(bool signedStore){
    vm={};trusted=signedStore;status=nullptr;
}
void Panel::paint(bool portable){
    int w=tft.width(),h=tft.height();
    tft.fillScreen(TH().bg);
    drawHeader("FPM");
    drawFooter(vm.state==Machine::Ready ? "OK Run" : "Freslest", "BACK Close");
    fmui::label({12,44,w-24,15},image.name(),TH().accent,TH().bg);
    if(vm.state==Machine::Ready){
        fmui::format({12,60,w-24,16},TH().text,TH().bg,"v%lu  %s",(unsigned long)image.version(),image.developer());
        fmui::mono({12,79,w-24,12},native?"FPM2 / verified local game":trusted?"Signed by paired store":"UNSIGNED - only run trusted apps",TH().text,TH().bg);
        fmui::mono({12,95,w-24,12},native?"Card Craft 1.0.1 / F10 Exit":image.data[7]==3?"Screen + buttons":"Screen only",TH().dim,TH().bg);
        fmui::button({12,114,86,23},"Run",true);
        if(portable){
            fmui::button({110,114,128,23},uiLabel("FIRE Install"),installMask?fmui::State::Normal:fmui::State::Disabled);
            if(installMask)fmui::format({12,141,w-24,18},TH().text,TH().bg,"< %s >  %u B",uiLabel(party::targetName(volume)),unsigned(image.size));
            else fmui::label({12,141,w-24,18},uiLabel("No writable storage"),TH().text,TH().bg);
        }
        if(status)fmui::mono({12,164,w-24,12},status,TH().accent,TH().bg);
        return;
    }
    for(unsigned i=0;i<vm.boxes;++i){
        auto b=vm.shapes[i];
        if(12+b.x+b.w<=w && 62+b.y+b.h<h-23)tft.fillRect(12+b.x,62+b.y,b.w,b.h,b.color);
    }
    for(unsigned i=0;i<vm.rows;++i)
        fmui::mono({12,62+int(i)*12,w-24,12},vm.lines[i],TH().text,TH().bg);
    const char *note=vm.error?vm.error:vm.state==Machine::Waiting?"Press a button":vm.state==Machine::Done?"Finished":"";
    fmui::mono({12,166,w-24,13},note,TH().accent,TH().bg);
}
bool Panel::input(bool portable){
    unsigned key=bOk.pressed()?1:bUp.pressed()?2:bDown.pressed()?3:bLeft.pressed()?4:bRight.pressed()?5:bFire.pressed()?6:0;
    if(vm.state==Machine::Ready){
        if(portable && installMask && (key==6 || usbInputHit(110,114,128,23)))return true;
        if(portable && installMask && (key==4 || key==5)){
            do { volume=(volume+(key==5?1:2))%3; }while(!(installMask&(1u<<volume)));
            status=nullptr;paint(true);
        }
        if(key!=1 && !usbInputHit(12,114,86,23))return false;
        if(native){
            if(!fpm2::start(this)){status="Cannot start. Check PSRAM.";paint(portable);}
            return false;
        }
        vm.begin();key=0;
    }
    if(vm.tick(image,millis(),key))paint(portable);
    return false;
}
}
