#include "files_host_platform.h"
#include "ui_layout.h"
#include "fmui_controls.h"
#include <cstdlib>
#include <ctime>
#include <array>
#include <filesystem>
#include <fstream>
#include <utility>
#define FRESLEST_VIDEO_HOST_TEST
static int allocations,failAfter=-1;
static uint64_t clockUs;
static uint32_t presented;
static uint64_t esp_timer_get_time(){return clockUs;}
static uint32_t gfxPresentationCount(){return presented;}
static void gfxDamage(int x,int y,int w,int h){
    assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=tft.width()&&y+h<=tft.height());
}
static bool desktopOpenApp(int){return false;}
static uint64_t freslestSdIdentity(){return testSd?testIdentity:0;}
constexpr unsigned MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
constexpr int APP_VIDEO=100;
static void *heap_caps_malloc(size_t n,unsigned){
    if(failAfter==0)return nullptr;
    --failAfter;++allocations;return malloc(n);
}
static void heap_caps_free(void *p){if(p)--allocations;free(p);}
struct Console {void printf(const char *,...){}} Serial;
#include "movie.h"
constexpr int APP_FILES=101;
static void gfxInvalidate(){}
bool videoFileName(const char *);
namespace movie {
const char *play(const char *path,bool,bool,uint32_t,bool *complete){
    *complete=!strcmp(path,"finished.fsv");
    return *complete?nullptr:"Cannot read FSV1";
}
}
#include "app_video.cpp"
static void tick(unsigned delta=33,bool submitted=true){
    clockUs+=delta*1000;
    videoLoop(clockUs/1000);
    if(submitted)++presented;
    videoPresented();
}
static void press(Button &button){
    button.pressedEdge=true;tick(1);button.pressedEdge=false;
}
int main(){
    assert(fmui::prepareAtlas());
    std::filesystem::create_directories("testcard/sub");
    std::filesystem::copy_file("clip.avi","testcard/sub/Movie.AVI",std::filesystem::copy_options::overwrite_existing);
    std::ofstream("testcard/sub/text.txt")<<"test";
    std::ofstream("invalid.avi")<<"not an AVI";
    hostUsbRoot="testcard";sdRoot="testcard";
    testSd=true;
    hostUsb.state=UsbStorageState::Ready;hostUsb.revision=7;
    for(int width:{320,480}){
        tft.w=width;
        videoEnter();press(bRight);assert(mode==Picker&&disk==1);
        assert(picker->count()==1&&picker->entry(0)->directory);
        press(bOk);assert(picker->count()==1&&!picker->entry(0)->directory);
        press(bOk);assert(mode==Playing&&locked);
        tick(160,false);assert(stream->decoded==1&&!stream->skipped&&!stream->submitted);
        tick(75);assert(stream->decoded==2&&stream->skipped==1&&stream->submitted==1);
        press(bOk);assert(mode==Paused);
        tick(1100);assert(stream->decoded==2);
        press(bOk);assert(mode==Playing);
        for(int i=0;i<20;++i)tick(34);
        assert(mode==Ended&&!stream&&!locked);
        press(bOk);assert(mode==Playing);tick(1);press(bFire);assert(mode==Picker&&!stream);
        press(bRight);assert(disk==2&&mode==Picker&&!usbLocks);
        press(bOk);press(bOk);assert(usbLocks==1&&stream);
        ++hostUsb.revision;tick(800);assert(mode==Failed&&!usbLocks);
        videoExit();assert(!allocations);
        std::array<double,24> elapsed{};
        for(int i=0;i<24;++i){
            const auto start=clock();
            assert(videoFromFiles("clip.avi",i%3,i%3==2?hostUsb.revision:i%3==1?testIdentity:1));
            assert(entered==APP_VIDEO);videoEnter();assert(mode==Playing);
            tick(1);assert(stream->submitted==1 && stream->decoded==1);
            elapsed[i]=double(clock()-start)*1e6/CLOCKS_PER_SEC;
            videoExit();assert(!stream&&!locked&&!usbLocks&&!allocations);
        }
        std::sort(elapsed.begin(),elapsed.end());
        printf("Video Player %d host ASan open to first mock submission median %.1f CPU us (24 runs)\n",
            width,(elapsed[11]+elapsed[12])/2);
        for(int n=0;n<3;++n){
            failAfter=n;assert(videoFromFiles("clip.avi",0,1));videoEnter();
            assert(mode==Failed&&!stream&&!locked&&!allocations);videoExit();
        }
        failAfter=-1;
        assert(videoFromFiles("finished.fsv",2,hostUsb.revision));videoEnter();
        assert(mode==Opening);tick(1);assert(mode==Ended&&!locked&&!usbLocks);
        press(bOk);assert(mode==Opening);tick(1);assert(mode==Ended);videoExit();
        for(auto path:{"invalid.avi","empty.fsv","missing.avi"}){
            assert(videoFromFiles(path,0,1));videoEnter();
            if(mode==Opening)tick(1);
            assert(mode==Failed&&!stream&&!locked);videoExit();
        }
        assert(videoFromFiles("clip.avi",1,testIdentity));videoEnter();press(bOk);
        ++testIdentity;tick(750);assert(mode==Failed&&!stream&&!locked);videoExit();
        assert(!allocations);
    }
    puts("PASS Video Player: filtered folders, file association, pause, skip, EOF, replay, ejection, failed allocation and cleanup");
}
