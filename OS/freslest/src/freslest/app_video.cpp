#include "avi_mjpeg.h"
#include "movie.h"
#include "file_browser.h"
#include "usb_storage.h"
#include "storage_init.h"
#include <new>
#include <strings.h>
#include <algorithm>
#ifndef FRESLEST_VIDEO_HOST_TEST
#include "apps.h"
#include "desktop.h"
#include "../../gfx.h"
#include "../../input.h"
#include "../../usb_input.h"
#include "ui_layout.h"
#include "fmui_controls.h"
#include <esp_heap_caps.h>
#include <esp_timer.h>
#endif

namespace {
using fmui::Rect;
enum Mode : uint8_t { Picker, Opening, Playing, Paused, Ended, Failed };
Mode mode=Picker;
FileBrowser *picker=nullptr;
unsigned disk,selection;
uint64_t media;
char path[FileBrowser::PATH_SIZE+64];
bool queued=false,locked=false,fromFiles=false;
const char *message=nullptr;
const char *const volumes[]={"Internal","SD Card","USB"};
uint32_t pollAt=0;
struct Stream {
    mjpeg::Reader reader;
    mjpeg::Image image;
    uint8_t *jpeg;
    uint64_t epoch,pausedAt,readUs,decodeUs,blitUs,presentUs,submittedAt;
    uint32_t decoded,skipped,submitted,previous;
    bool pending;
};
Stream *stream=nullptr;
void *allocate(size_t n){return heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);}
bool avi(const char *name){
    auto dot=strrchr(name,'.');
    return dot && !strcasecmp(dot,".avi");
}
uint64_t identity(){
    if(disk==1)return freslestSdIdentity();
    auto info=usbStorageInfo();
    return disk==0?1:info.state==UsbStorageState::Ready?info.revision:0;
}
void release(){
    if(locked){
        if(disk==1)freslestSdRelease();
        if(disk==2)usbStorageUnlock();
        locked=false;
    }
}
bool valid(){
    return media && media==identity() && (disk!=1 || freslestSdVerify(media));
}
bool acquire(){
    locked=disk==1?freslestSdAcquire():disk==2?usbStorageLock():freslestStorageEnsure();
    if(locked && valid())return true;
    release();return false;
}
void closeStream(){
    if(stream){
        Stream &s=*stream;
        if(s.reader.file)fclose(s.reader.file);
        if(s.decoded)Serial.printf("VIDEO decoded=%lu skipped=%lu submitted=%lu read_us=%llu decode_fit_us=%llu blit_us=%llu submit_us=%llu\n",
            (unsigned long)s.decoded,(unsigned long)s.skipped,(unsigned long)s.submitted,s.readUs,s.decodeUs,s.blitUs,s.presentUs);
        heap_caps_free(s.jpeg);heap_caps_free(s.image.pixels);
        s.~Stream();heap_caps_free(stream);stream=nullptr;
    }
    release();
}
int top(){return uiHeaderHeight(tft.width());}
int controlsY(){return tft.height()-52;}
int rows(){return (tft.height()-24-top()-48)/21;}
Rect tab(int i,int y){
    const int cell=(tft.width()-16)/3;
    return {8+i*cell,y,cell-4,24};
}
bool hit(Rect r){return usbInputHit(r.x,r.y,r.w,r.h);}
void bar(){
    const int w=tft.width(),y=controlsY();
    tft.fillRect(0,y-16,w,44,TH().bg);
    const char *names[]={"Open",mode==Playing?"Pause":mode==Ended?"Replay":"Play","Stop"};
    for(int i=0;i<3;++i)fmui::button(tab(i,y),uiLabel(names[i]),i==1);
    if(stream)fmui::meter({8,y-10,w-16,4},stream->reader.index,stream->reader.frames);
    gfxDamage(0,y-16,w,44);
}
void draw(){
    const int w=tft.width(),y=top();
    tft.fillScreen(TH().bg);drawHeader("Video Player");
    drawFooter(mode==Picker || mode==Failed?"L/R Drive  OK Open":mode==Opening?"OK Pause  FIRE FPS":"OK Pause  FIRE Stop","BACK");
    if(mode==Opening){
        fmui::label({10,y+30,w-20,22},uiLabel("Opening FSV video"),TH().accent,TH().bg,fmui::Center);
        gfxDamage(0,0,w,tft.height());
        return;
    }
    if(mode==Picker || mode==Failed){
        for(int i=0;i<3;++i)fmui::button(tab(i,y+2),uiLabel(volumes[i]),i==int(disk));
        const char *hint=message?uiLabel(message):"FSV1 / MJPEG AVI";
        fmui::label({10,y+28,w-20,18},hint,TH().accent,TH().bg);
        if(picker && mode==Picker){
            int n=rows();
            for(unsigned i=0,base=selection/n*n;i<unsigned(n);++i){
                auto e=picker->entry(base+i);
                if(!e)break;
                fmui::row({8,y+46+int(i)*21,w-16,19},e->name,selection==base+i,e->directory?uiLabel("Folder"):nullptr);
            }
        }
        if(mode==Failed)fmui::button({12,y+56,w-24,28},uiLabel("Open"),true);
    }else{
        tft.fillRect(0,y,w,controlsY()-16-y,0);
        if(mode==Ended)fmui::label({8,y+16,w-16,24},uiLabel("End of video"),0xffff,0,fmui::Center);
        bar();
    }
    gfxDamage(0,0,w,tft.height());
}
void fail(const char *reason){
    closeStream();message=reason;mode=Failed;draw();
}
void browse(int direction=0){
    unsigned entry=selection;closeStream();selection=0;message=nullptr;mode=Picker;fromFiles=false;
    if(!picker){
        void *mem=allocate(sizeof(FileBrowser));
        if(!mem){fail("Not enough memory");return;}
        picker=new(mem)FileBrowser("/littlefs",videoFileName);
    }
    if(!direction){
        media=identity();
        picker->selectMount(disk==1?freslestSdRoot():disk==2?usbStorageRoot():"/littlefs");
    }
    if(!acquire()){fail("Drive unavailable. OK retries.");return;}
    bool ok=direction==0?picker->refresh():direction==1?picker->openDirectory(entry):
            direction==-1?picker->parent():picker->changeBatch(direction>0);
    release();
    if(!ok){fail("Cannot read folder");return;}
    if(direction==-2 && picker->count())selection=picker->count()-1;
    if(!picker->count())message="No video files";
    draw();
}
void play(){
    closeStream();
    // Defer the full-screen player until the desktop has committed the window.
    if(movie::isMovie(path)){mode=Opening;draw();return;}
    if(!avi(path)){fail("Damaged video");return;}
    if(!acquire()){fail("Drive unavailable. OK retries.");return;}
    auto mem=allocate(sizeof(Stream));
    if(!mem){fail("Not enough memory");return;}
    stream=new(mem)Stream{};
    auto &s=*stream;
    if(!s.reader.open(fopen(path,"rb"))){fail("Use single-stream MJPEG AVI");return;}
    s.image.fit(s.reader.width,s.reader.height,tft.width(),controlsY()-16-top());
    s.jpeg=static_cast<uint8_t*>(allocate(mjpeg::MaxFrame));
    s.image.pixels=static_cast<uint16_t*>(allocate(s.image.w*s.image.h*2));
    if(!s.jpeg||!s.image.pixels){fail("Not enough memory");return;}
    mode=Playing;draw();s.epoch=esp_timer_get_time();
}
void step(){
    auto &s=*stream;
    auto &r=s.reader;
    uint64_t now=esp_timer_get_time();
    // The first window paint can take several frame intervals on SPI.
    if(!s.decoded)s.epoch=now;
    auto due=r.due(now-s.epoch);
    if(r.index>due)return;
    if(r.index==r.frames){closeStream();mode=Ended;draw();return;}
    // Bounded catch-up. Skip whole independent chunks without decoding them.
    uint32_t bytes=0;
    for(int i=0;i<6 && r.index<due && r.index+1<r.frames;++i){
        if(!r.next(nullptr,bytes)){fail("Damaged video");return;}
        ++s.skipped;
    }
    if(r.index<due && r.index+1<r.frames){s.readUs+=esp_timer_get_time()-now;return;}
    if(!r.next(s.jpeg,bytes)){fail("Damaged video");return;}
    uint64_t decodedAt=esp_timer_get_time();s.readUs+=decodedAt-now;
    if(!s.image.decode(s.jpeg,bytes)){fail("Invalid JPEG frame");return;}
    uint64_t blitAt=esp_timer_get_time();s.decodeUs+=blitAt-decodedAt;++s.decoded;
    const auto &im=s.image;
    int x=(tft.width()-int(im.w))/2,y=top()+(controlsY()-16-top()-int(im.h))/2;
    tft.pushImage(x,y,im.w,im.h,im.pixels);gfxDamage(x,y,im.w,im.h);
    s.blitUs+=esp_timer_get_time()-blitAt;
    if(r.index==1 || r.index==r.frames || r.index%5==0)bar();
    s.previous=gfxPresentationCount();s.submittedAt=esp_timer_get_time();s.pending=true;
}
} // namespace

bool videoFileName(const char *name){
    return movie::isMovie(name)||avi(name);
}
bool videoFromFiles(const char *file,unsigned volume,uint64_t id){
    if(queued||volume>2||!id||strlen(file)>=sizeof(path)||!videoFileName(file))return false;
    strcpy(path,file);disk=volume;media=id;queued=true;
    if(desktopHasWindow()){
        if(!desktopOpenApp(APP_VIDEO)){queued=false;return false;}
    }else enterApp(APP_VIDEO);
    return true;
}
void videoEnter(){
    usbStorageBegin();
    if(queued){queued=false;fromFiles=true;play();}
    else {disk=0;browse();}
}
void videoExit(){
    closeStream();
    if(picker){picker->~FileBrowser();heap_caps_free(picker);picker=nullptr;}
    mode=Picker;
}
void videoPresented(){
    if(stream&&stream->pending){
        if(gfxPresentationCount()!=stream->previous){
            ++stream->submitted;stream->presentUs+=esp_timer_get_time()-stream->submittedAt;
        }
        stream->pending=false;
    }
}
void videoLoop(uint32_t now){
    if(mode==Opening){
        if(!acquire()){fail("Drive unavailable. OK retries.");return;}
        bool complete=false;
        const char *error=movie::play(path,disk==1,disk==2,uint32_t(media),&complete);
        release();
        gfxInvalidate();
        if(error){fail(error);return;}
        if(complete){mode=Ended;draw();return;}
        if(fromFiles){enterApp(desktopHasWindow()?APP_APPS:APP_FILES);return;}
        // The picker still owns its current folder and selection.
        mode=Picker;draw();return;
    }
    if(now-pollAt>=700){
        pollAt=now;
        if((stream&&!valid()) || (mode==Picker&&identity()!=media)){fail("Drive unavailable. OK retries.");return;}
    }
    if(bBack.pressed()){
        if(fromFiles)enterApp(desktopHasWindow()?APP_APPS:APP_FILES);
        else if(mode==Picker && picker && strcmp(picker->path(),"/"))browse(-1);
        else if(mode==Playing||mode==Paused||mode==Ended)browse();
        else enterApp(APP_APPS);
        return;
    }
    if(mode==Picker||mode==Failed){
        int target=bLeft.pressed()?(disk+2)%3:bRight.pressed()?(disk+1)%3:unsigned(3);
        for(int i=0;i<3;++i)if(hit(tab(i,top()+2)))target=i;
        if(target<3){disk=target;browse();return;}
        if(mode==Failed || !picker || !picker->count()){
            if(bOk.pressed() || hit({12,top()+56,tft.width()-24,28}))browse();
            return;
        }
        auto count=picker->count();
        if(bDown.pressed()||usbPointer.wheel<0){
            if(selection+1==count&&picker->hasNextBatch()){browse(2);return;}
            selection=(selection+1)%count;draw();
        }else if(bUp.pressed()||usbPointer.wheel>0){
            if(!selection&&picker->offset()){browse(-2);return;}
            selection=selection?selection-1:count-1;draw();
        }
        int n=rows(),y=top()+46;
        bool click=hit({8,y,tft.width()-16,n*21});
        if(click){
            unsigned index=selection/n*n+(usbPointer.y-y)/21;
            if(index>=count)return;
            selection=index;
        }
        if(click||bOk.pressed()){
            if(picker->entry(selection)->directory)browse(1);
            else if(picker->entryPath(selection,path,sizeof(path)))play();
            else fail("Path too long");
        }
        return;
    }
    if(bFire.pressed() || hit(tab(0,controlsY())) || hit(tab(2,controlsY()))){browse();return;}
    if(bOk.pressed()||hit(tab(1,controlsY()))){
        if(mode==Ended){play();return;}
        uint64_t t=esp_timer_get_time();
        if(mode==Playing){stream->pausedAt=t;mode=Paused;}
        else {stream->epoch+=t-stream->pausedAt;mode=Playing;}
        bar();return;
    }
    if(mode==Playing)step();
}
