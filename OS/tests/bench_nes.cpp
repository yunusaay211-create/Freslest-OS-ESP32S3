// CPU time on the host, never an estimate of physical display refresh rate.
#include <cassert>
#include <ctime>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <LovyanGFX.hpp>
#include "nes_core.h"
#include "nes_audio.h"
#include "mock_audio.h"
extern "C" {
#include "noftypes.h"
#include "osd.h"
}
bool soundEnabled=true;
int soundVolume=220;
uint32_t testMillis=0;
uint16_t testPixels[480*360];
static lgfx::LGFX_Device device;
lgfx::LGFXBase& tft=device;
static unsigned rows;
void lgfx::LGFX_Device::pushImage(int x,int y,int w,int h,const uint16_t *p){
    assert(x>=0&&y>=0&&x+w<=width()&&y+h<=height());
    for(int j=0;j<h;j++)memcpy(testPixels+(y+j)*480+x,p+j*w,w*2);
    rows+=h;
}
int main(int argc,char**argv){
    assert(argc==3);
    const int width=atoi(argv[2]);
    assert(width==320 || width==480);
    device.widthValue=width;
    device.heightValue=width==320 ? 240 : 320;
    printf("Client %dx%d\n",width,device.height());
    nesCoreSetFullscreen(true);
    assert(nesCoreStart(argv[1]));
    auto start=clock();
    for(unsigned f=0;f<600;f++){
        nesCoreFrame(true,(f&4)?1:0);
        mockAudioTick(133+(f%3==2));
    }
    auto audio=nesAudioStats();
    printf("NROM 600 frames CPU ms %.3f, sprite rows %u, audio drops %u underruns %u\n",
        (clock()-start)*1000./CLOCKS_PER_SEC,rows,audio.dropped,audio.underruns);
    assert(!audio.dropped&&!audio.underruns&&rows>=320);
    nesCoreStop();
    vidinfo_t info;osd_getvideoinfo(&info);
    auto *driver=info.driver;
    assert(!driver->init(256,240));
    bitmap_t* frame=bmp_create(256,240,0);
    rgb_t colors[256];
    for(int i=0;i<256;i++)colors[i]={i,i,i};
    driver->set_palette(colors);
    double timings[7];
    for(auto& sample:timings){
        start=clock();
        for(int i=0;i<500;i++){
            for(int y=0;y<240;y++)memset(frame->line[y],i+y,256);
            driver->custom_blit(frame,-1,nullptr);
        }
        sample=(clock()-start)*1e6/CLOCKS_PER_SEC/500;
    }
    std::sort(timings,timings+7);
    printf("%dx%d full redraw median CPU us/frame %.3f (7 x 500)\n",device.height()*4/3,device.height(),timings[3]);
    bmp_destroy(&frame);driver->shutdown();
}
