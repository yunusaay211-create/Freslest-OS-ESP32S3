"""Exercise production mount, probe, lease and free-space logic with independent failures."""
import subprocess
from pathlib import Path

base=Path(__file__).resolve().parent
app=base.parent/'freslest/src/freslest'
src=(app/'storage_init.cpp').read_text()
storage=src[src.index('namespace {'):src.index('bool blank(')]+'}\n'+src[src.index('void freslestSdBegin()'):]
vol=(app/'party_storage.cpp').read_text()
vol=vol[vol.index('bool present('):vol.index('struct Disk')]
code=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "storage_init.h"
#include "party_policy.h"
using namespace party;
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(a)
#define portEXIT_CRITICAL(a)
#define FL_HAS(x) 1
#define PIN_SD_CS 0
#define PIN_TFT_CS 10
#define PIN_TFT_SCK 12
#define PIN_SD_MISO 46
#define PIN_TFT_MOSI 11
#define HIGH 1
#define OUTPUT 1
#define pdPASS 1
#define ESP_OK 0
int millis(){return 0;}
void delay(int){} void digitalWrite(int,int){} void pinMode(int,int){}
void vTaskDelete(void*){}
int xTaskCreate(void(*f)(void*),const char*,int,void*,int,void*){f(nullptr);return 1;}
struct {bool begin(int,int,int){return true;}} SPI;
struct {void println(const char*){}} Serial;
struct {
    bool mounted=true,readable=true;
    unsigned cid=0, sector=2, begins=0;
    template<class... T>bool begin(T...){++begins;return mounted;}
    void end(){}
    bool readCID(uint8_t *p){memset(p,cid,16);return cid!=0;}
    bool readRAW(uint8_t *p,int){memset(p,sector,512);return readable;}
} SD;
enum class UsbStorageState {Ready,Absent};
struct UsbState {UsbStorageState state;};
UsbState usbStorageInfo(){return {UsbStorageState::Ready};}
bool usbInputHostMode(){return true;}
const char*root(unsigned){return "/sd";}
bool flash=true,capacity=false;
bool esp_littlefs_mounted(const char*){return flash;}
int esp_littlefs_info(const char*,size_t *n,size_t *used){*n=123;*used=23;return capacity?0:1;}
int esp_vfs_fat_info(const char*,uint64_t *n,uint64_t *free){
    *n=1ULL<<34;*free=1ULL<<33;return capacity?0:1;
}
'''+storage+vol+r'''
int main(){
    freslestSdBegin();
    assert(freslestSdMounted()); // CID failed, but the mount and data path work.
    auto id=freslestSdIdentity();
    assert(id && freslestSdAcquire() && freslestSdVerify(id));
    freslestSdPoll(3100);assert(SD.begins==1);freslestSdRelease();
    auto sd=volumeUnlocked(Sd);
    assert(sd.mounted && !sd.free);
    assert(volumeUnlocked(Internal).mounted && volumeUnlocked(Usb).mounted);
    assert(volumeUnlocked(Usb).free==0);
    capacity=true;
    PartyVolume drives[3]={volumeUnlocked(Internal),volumeUnlocked(Sd),volumeUnlocked(Usb)};
    assert(drives[Internal].free==100 && drives[Usb].free==1ULL<<33);
    assert(plan(100,255646,7,drives,false).enabled==4);
    SD.sector++;assert(!freslestSdVerify(id));
    SD.readable=false;freslestSdPoll(6200);assert(!freslestSdMounted());
    SD.mounted=false;freslestSdPoll(9300);assert(!freslestSdMounted());
    SD.mounted=SD.readable=true;SD.cid=4;freslestSdPoll(12400);
    assert(freslestSdMounted()&&!freslestSdVerify(id));
    drives[Sd]=volumeUnlocked(Sd);
    assert(plan(100,255646,7,drives,false).enabled==6);
    assert(plan(100,255646,7,drives,true).enabled==2);
    auto known=freslestSdIdentity();SD.cid=5;assert(!freslestSdVerify(known));
    flash=false;assert(!volumeUnlocked(Internal).mounted);
    puts("PASS mount vs capacity, CID fallback, read-only, 16 GiB, leases, unplug/swap, USB role");
}
'''
out=base/'host_build';out.mkdir(exist_ok=True)
binary=out/'inventory'
subprocess.run(['g++','-std=c++17','-I'+str(app),'-I'+str(base/'stubs'),'-x','c++','-','-o',binary],input=code,text=True,check=True)
subprocess.run([binary],check=True,cwd=out)
