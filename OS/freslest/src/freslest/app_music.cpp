#include "apps.h"
#include "audio_manager.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "fmui_controls.h"
#include "ui_layout.h"
#include "desktop.h"
#include "coreboost.h"
#include "storage_io.h"
#include "wave_pcm.h"
#include "movie_audio.h"
#include <new>
#include <esp_attr.h>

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
// WAV files use the board's PWM output. The DFPlayer has its own microSD
// and is never asked to open an ESP VFS path.
struct WaveSource {
    char name[320];
    unsigned volume;
    uint64_t generation;
    int16_t block[2048];
};
EXT_RAM_BSS_ATTR WaveSource source;
std::atomic<bool> workerDone{true},cancelWave{false};
std::atomic<unsigned> samples{0};
const char *workerError=nullptr;
movie::Audio *pwm=nullptr;
bool queuedWave=false,waveMode=false,paused=false;
unsigned previousTime=0;
void waveReader(void*){
    {
        termfs::Request request{};
        const auto v=source.volume;
        request.media[v]=source.generation;
        storage::Mounts mounts{request,cancelWave,nullptr};
        FILE *file=mounts.acquire(v)&&mounts.valid(v)?fopen(source.name,"rb"):nullptr;
        auto *pcm=new(std::nothrow) WavePcm;
        if(!file || !pcm || !pcm->open(file))workerError="Cannot read PCM WAV";
        else{
            unsigned checked=millis();
            while(!cancelWave){
                if(v==2 || millis()-checked>=500){
                    checked=millis();
                    if(!mounts.valid(v)){workerError="Storage changed";break;}
                }
                if(!samples){
                    int n=pcm->read(source.block,2048);
                    if(n<0){workerError="WAV read failed";break;}
                    if(!n)break;
                    samples=n;
                }
                vTaskDelay(pdMS_TO_TICKS(5)+1);
            }
        }
        if(file)fclose(file);
        delete pcm;
    }
    workerDone=true;
    vTaskDelete(nullptr);
}
void closeWave(){
    cancelWave=true;
    if(pwm){pwm->end();delete pwm;pwm=nullptr;}
}
void waveScreen(const char *error=nullptr){
    using namespace fmui;
    const auto &th=TH();
    int w=tft.width(),y=uiHeaderHeight(w)+8;
    tft.fillScreen(th.bg);drawHeader("Music Player");drawFooter("OK Pause  U/D Volume","BACK Files");
    char text[64];
    snprintf(text,sizeof(text),"PCM WAV  /  PWM     %s",storage::path(source.volume));
    label({12,y,w-24,18},text,th.dim,th.bg);
    auto *base=strrchr(source.name,'/');
    label({12,y+23,w-24,20},base?base+1:source.name,th.text,th.bg);
    if(error)label({12,y+54,w-24,22},uiLabel(error),TFT_RED,th.bg);
    else{
        unsigned seconds=pwm->pos/24000;
        previousTime=seconds;
        snprintf(text,sizeof(text),"%u:%02u    %s %d%%",seconds/60,seconds%60,uiLabel("Volume"),soundVolume*100/255);
        label({12,y+50,w-24,20},text,th.text,th.bg);
        for(int i=1;i<6;i++)if(i!=2)button(key(i),uiLabel(i==1?(paused?"Play":"Pause"):i==3?"Stop":i==4?"Volume -":"Volume +"),i==1);
    }
}
void startWave(){
    queuedWave=false;waveMode=true;paused=false;
    workerError=nullptr;samples=0;cancelWave=false;
    if(!soundEnabled || !FL_HAS(PWM)){
        waveScreen("Enable sound and PWM output");return;
    }
    pwm=new(std::nothrow) movie::Audio;
    if(pwm && pwm->begin() && pwm->pwm && boost::ioHeadroom(6144)){
        workerDone=false;
        if(xTaskCreatePinnedToCore(waveReader,"wav_io",6144,nullptr,2,nullptr,boost::ioCore())==pdPASS){
            waveScreen();return;
        }
        workerDone=true;
    }
    closeWave();waveScreen("PWM or memory unavailable");
}
void playWave(){
    int k=bOk.pressed()?1:bFire.pressed()?3:bDown.pressed()?4:bUp.pressed()?5:-1;
    for(int i=1;i<6;i++)if(i!=2){auto r=key(i);if(usbInputHit(r.x,r.y,r.w,r.h))k=i;}
    if(bBack.pressed()||k==3){enterApp(desktopHasWindow()?APP_APPS:APP_FILES);return;}
    if(!pwm)return;
    const bool done=workerDone.load();
    if((done&&workerError)||storage::generation(source.volume)!=source.generation){
        closeWave();waveScreen(done&&workerError?workerError:"Storage changed");return;
    }
    if(k==1)paused=!paused;
    if(k>=4){soundVolume=constrain(soundVolume+(k==4?-9:9),0,255);volumeChanged=true;}
    unsigned n=samples;
    if(n && pwm->feed(source.block,n,soundVolume))samples=0;
    pwm->playing=!paused && (pwm->written>=4096 || done);
    if(done && !samples && pwm->pos==pwm->written){
        closeWave();waveScreen("Stopped");return;
    }
    if(k>=0 || previousTime!=pwm->pos/24000)waveScreen();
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
    label({12,top+140,w-24,18},"WAV / PWM: Files",th.dim,th.bg);
}
}
bool musicFromFiles(const char *file,unsigned volume,uint64_t id){
    if(queuedWave||!workerDone||volume>=3||!id||strlen(file)>=sizeof(source.name))return false;
    strcpy(source.name,file);source.volume=volume;source.generation=id;queuedWave=true;
    if(desktopHasWindow()){
        if(!desktopOpenApp(APP_MUSIC)){queuedWave=false;return false;}
    }else enterApp(APP_MUSIC);
    return true;
}
void musicEnter(){
    musicOwn(true);pressed=-1;volumeChanged=false;
    if(queuedWave)startWave();else paint();
}
void musicExit(){
    if(waveMode){closeWave();waveMode=false;}
    musicOwn(false);
    if(volumeChanged){settingsSave();volumeChanged=false;}
}
void musicLoop(uint32_t now){
    if(waveMode){playWave();return;}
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
