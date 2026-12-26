#include "apps.h"
#include "audio_manager.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "fmui_controls.h"
#include "ui_layout.h"

namespace {
MusicInfo shown{};
int pressed=-1;
uint32_t feedbackUntil;
bool volumeChanged;
fmui::Rect key(int i){
    int w=tft.width(), x=10, y=uiHeaderHeight(w)+74, n=4;
    if(i>=4){i-=4;n=2;y+=34;}
    int cell=(w-2*x)/n;
    return {x+i*cell,y,cell-4,28};
}
void paint(){
    using namespace fmui;
    const auto &th=TH();
    int w=tft.width(),top=uiHeaderHeight(w);
    shown=musicInfo();
    tft.fillScreen(th.bg);
    drawHeader("Music Player");
    drawFooter("L/R Track  U/D Volume","BACK");
    static const char *const states[]={"DFPlayer disabled","Checking module...","No DFPlayer reply",
        "No SD card or tracks","DFPlayer error","Stopped","Playing","Paused"};
    label({12,top,w-24,20},"DFPlayer Mini  /  SD",th.dim,th.bg);
    const bool usable=soundEnabled&&shown.status>=MusicStatus::Stopped;
    label({12,top+20,w-24,19},uiLabel(soundEnabled?states[unsigned(shown.status)]:"Sound is off"),th.text,th.bg);
    char info[58];
    snprintf(info,sizeof info,"%s %u / %u    %s %d%%",uiLabel("Track"),shown.track,shown.tracks,
             uiLabel("Volume"),(soundVolume*100+127)/255);
    if(!shown.track)snprintf(info,sizeof info,"%s  --    %s %d%%",uiLabel("Track"),uiLabel("Volume"),(soundVolume*100+127)/255);
    label({12,top+39,w-24,18},info,th.text,th.bg);
    meter({12,top+60,w-24,5},soundEnabled?soundVolume:0,255);
    const char *const keys[]={"Previous",shown.status==MusicStatus::Playing?"Pause":"Play","Next","Stop","Volume -","Volume +"};
    for(int i=0;i<6;++i){
        bool enabled=i==3?shown.status!=MusicStatus::Disabled:i>=4?soundEnabled&&shown.status!=MusicStatus::Disabled:usable;
        button(key(i),uiLabel(keys[i]),!enabled?State::Disabled:i==pressed?State::Pressed:i==1?State::Focused:State::Normal);
    }
}
}
void musicEnter(){
    musicOwn(true);pressed=-1;volumeChanged=false;paint();
}
void musicExit(){
    musicOwn(false);
    if(volumeChanged){settingsSave();volumeChanged=false;}
}
void musicLoop(uint32_t now){
    if(bBack.pressed()){enterApp(APP_APPS);return;}
    int k=bLeft.pressed()?0:bOk.pressed()?1:bRight.pressed()?2:bFire.pressed()?3:bDown.pressed()?4:bUp.pressed()?5:-1;
    for(int i=0;i<6;++i){auto r=key(i);if(usbInputHit(r.x,r.y,r.w,r.h))k=i;}
    bool redraw=false;
    if(k>=4 && soundEnabled && musicInfo().status!=MusicStatus::Disabled){
        int next=constrain(soundVolume+(k==4?-9:9),0,255);
        if(next!=soundVolume){soundVolume=next;soundApply();volumeChanged=redraw=true;}
    }else if(k>=0 && k<4)redraw=musicCommand(MusicAction(k));
    if(redraw){pressed=k;feedbackUntil=now+120;}
    else if(pressed>=0&&int32_t(now-feedbackUntil)>=0){pressed=-1;redraw=true;}
    auto current=musicInfo();
    if(redraw||current.status!=shown.status||current.track!=shown.track||current.tracks!=shown.tracks)paint();
}
