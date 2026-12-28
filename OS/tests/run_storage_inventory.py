"""Exercise production mount, probe, lease and free-space logic with independent failures."""
import subprocess,tempfile
from pathlib import Path

base=Path(__file__).resolve().parent
app=base.parent/'freslest/src/freslest'
src=(app/'storage_init.cpp').read_text()
storage=src[src.index('namespace {'):src.index('} // namespace')]+'}\n'+src[src.index('void freslestSdBegin()'):]
vol=(app/'party_storage.cpp').read_text()
vol=vol[vol.index('bool present('):vol.index('struct Disk')]
code=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "storage_init.h"
#include "storage_guard.h"
#include <sys/stat.h>
#include <unistd.h>
#define FRESLEST_SD_ROOT "./sd"
#define OUTPUT_OPEN_DRAIN 4
#define PULLUP 8
#define ESP_ERR_NO_MEM 257
#define ESP_ERR_INVALID_STATE 259
int lastSD=3;
int sdcard_last_error(){return lastSD;}
unsigned clockHz;
unsigned sdcard_clock_hz(){return clockHz;}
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
    template<class T>bool begin(int,T&,unsigned hz,const char*,int maxFiles,bool format,bool openDrain){
        assert(!format&&openDrain&&maxFiles==6);clockHz=hz;++begins;return mounted;
    }
    void end(){}
    bool readCID(uint8_t *p){memset(p,cid,16);return cid!=0;}
    bool readRAW(uint8_t *p,int){memset(p,sector,512);return readable;}
} SD;
enum class UsbStorageState {Ready,Absent};
bool usbReadOnly=false;
struct UsbState {UsbStorageState state;bool readOnly;};
UsbState usbStorageInfo(){return {UsbStorageState::Ready,usbReadOnly};}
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
    freslestSdBegin(); // No directory: a successful mount is insufficient
    assert(!freslestSdMounted() && freslestSdInfo().error==1);
    assert(!mkdir(FRESLEST_SD_ROOT,0700));
    freslestSdPoll(700);assert(clockHz==10000000);
    assert(!freslestSdEject() || freslestSdInfo().state==SdState::Ejected);
    assert(freslestSdRetry() && freslestSdMounted() && clockHz==20000000);
    unsigned start=SD.begins;
    assert(freslestSdMounted()); // CID failed, but the mount and data path work.
    auto id=freslestSdIdentity();
    assert(id && freslestSdAcquire() && freslestSdVerify(id));
    freslestSdPoll(3100);assert(SD.begins==start && !freslestSdEject() && freslestSdBusy());freslestSdRelease();
    auto sd=volumeUnlocked(Sd);
    assert(sd.mounted && !sd.free);
    assert(volumeUnlocked(Internal).mounted && volumeUnlocked(Usb).mounted);
    assert(volumeUnlocked(Usb).free==0);
    capacity=true;
    PartyVolume drives[3]={volumeUnlocked(Internal),volumeUnlocked(Sd),volumeUnlocked(Usb)};
    assert(drives[Internal].free==100 && drives[Usb].free==1ULL<<33);
    assert(plan(100,255646,7,drives,false).enabled==4);
    usbReadOnly=true;drives[Usb]=volumeUnlocked(Usb);
    assert(drives[Usb].mounted && drives[Usb].readOnly && !plan(100,255646,7,drives,false).enabled);
    usbReadOnly=false;drives[Usb]=volumeUnlocked(Usb);
    SD.sector++;assert(!freslestSdVerify(id));
    SD.readable=false;freslestSdPoll(6200);assert(!freslestSdMounted());
    SD.mounted=false;freslestSdPoll(9300);assert(!freslestSdMounted());
    SD.mounted=SD.readable=true;SD.cid=4;freslestSdPoll(12400);
    assert(freslestSdMounted()&&!freslestSdVerify(id));
    drives[Sd]=volumeUnlocked(Sd);
    assert(plan(100,255646,7,drives,false).enabled==6);
    assert(plan(100,255646,7,drives,true).enabled==2);
    auto known=freslestSdIdentity();SD.cid=5;assert(!freslestSdVerify(known));
    SD.cid=4;SD.readable=false;SD.cid=0;freslestSdPoll(15500);
    assert(!freslestSdMounted());SD.cid=4;SD.readable=true;freslestSdPoll(18600);
    assert(freslestSdMounted() && known!=freslestSdIdentity()); // fresh mount even if the CID matches
    assert(freslestSdEject() && !freslestSdAcquire() && !freslestSdMounted());
    assert(freslestSdInfo().state==SdState::Ejected);freslestSdPoll(39999);assert(!freslestSdMounted());
    SD.mounted=false;lastSD=13;
    assert(freslestSdRetry() && freslestSdInfo().error==13);
    start=SD.begins;freslestSdPoll(70000);assert(start==SD.begins);
    lastSD=1;assert(freslestSdRetry());freslestSdPoll(500);freslestSdPoll(1500);freslestSdPoll(3500);
    assert(clockHz==1000000 && SD.begins==start+4);
    freslestSdPoll(90000);assert(SD.begins==start+4);
    SD.mounted=true;assert(freslestSdRetry());
    for(unsigned i=0;i<20;i++){
        uint64_t before=freslestSdIdentity();
        assert(freslestSdAcquire());
        SD.cid=0;SD.readable=false;
        assert(!freslestSdVerify(before) && !freslestSdAcquire());
        assert(driverMounted);freslestSdRelease();
        freslestSdPoll(3001);assert(!driverMounted);
        SD.cid=4;SD.readable=true;
        freslestSdPoll(6002);assert(freslestSdMounted() && !freslestSdVerify(before));
    }
    assert(freslestSdEject() && !rmdir(FRESLEST_SD_ROOT));
    flash=false;assert(!volumeUnlocked(Internal).mounted);
    puts("PASS mount vs capacity, CID fallback, read-only, 16 GiB, leases, unplug/swap, USB role");
}
'''
out=base/'host_build';out.mkdir(exist_ok=True)
binary=out/'inventory'
subprocess.run(['g++','-std=c++17','-g','-fsanitize=address,undefined','-I'+str(app),'-I'+str(base/'stubs'),'-x','c++','-','-o',binary],input=code,text=True,check=True)
with tempfile.TemporaryDirectory() as td:
    subprocess.run([binary],check=True,cwd=td)
