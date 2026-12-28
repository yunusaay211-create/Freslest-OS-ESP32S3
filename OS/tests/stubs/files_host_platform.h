#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cassert>
#include <string>
#include <vector>
#include "../../freslest/usb_input.h"
#include "../../freslest/src/freslest/usb_storage.h"
struct Button{bool pressedEdge=false;bool pressed()const{return pressedEdge;}};inline Button bBack,bUp,bDown,bLeft,bRight,bOk,bFire;inline UsbPointer usbPointer;
inline bool usbInputHit(int x,int y,int w,int h){return usbPointer.visible&&usbPointer.click&&usbPointer.x>=x&&usbPointer.x<x+w&&usbPointer.y>=y&&usbPointer.y<y+h;}
inline bool freslestStorageEnsure(){return true;}inline const char* freslestStorageStatus(){return "Ready";}
inline UsbStorageInfo hostUsb;
inline const char *hostUsbRoot="/usb";
inline unsigned usbLocks=0,ejects=0,retries=0,modeSwitches=0;
inline bool hostPC=false;
inline unsigned storageBegins=0;inline bool usbStorageBegin(){++storageBegins;return true;}
inline UsbStorageInfo usbStorageInfo(){return hostUsb;}
inline const char *usbStorageRoot(){return hostUsbRoot;}
inline bool usbStorageLock(){if(hostUsb.state!=UsbStorageState::Ready)return false;usbLocks++;return true;}
inline void usbStorageUnlock(){assert(usbLocks);usbLocks--;}
inline bool usbStorageEject(){ejects++;hostUsb.state=UsbStorageState::Ejected;hostUsb.revision++;return true;}
inline bool usbStorageRetry(){retries++;return true;}
inline bool usbInputDeviceMode(){return hostPC;}
inline bool usbInputSwitchMode(bool pc){hostPC=pc;modeSwitches++;return true;}
struct Theme{unsigned bg=0,panel=1,text=2,dim=3,selbg=4,accent=5;};inline Theme theme;inline Theme& TH(){return theme;}
struct Display{
#ifdef FRESLEST_TEST_NATIVE_UI
 int w=320;
#else
 int w=480;
#endif
 int x=0,y=0,size=1;std::vector<std::string> words;int width(){return w;}int height(){return w==320?240:320;}
 void bounds(int a,int b,int ww,int hh){assert(a>=0&&a+ww<=w&&b>=(w==320?36:44)&&b+hh<=height()-24);}
 unsigned images=0;
 void pushImage(int a,int b,int x,int y,const uint16_t *p){assert(p);bounds(a,b,x,y);++images;}
 void fillScreen(unsigned){words.clear();}void fillRect(int x,int y,int w,int h,unsigned){bounds(x,y,w,h);}
 void fillRoundRect(int x,int y,int w,int h,int,unsigned c){fillRect(x,y,w,h,c);}void drawRoundRect(int x,int y,int w,int h,int,unsigned c){fillRect(x,y,w,h,c);}
 void drawRect(int x,int y,int w,int h,unsigned c){fillRect(x,y,w,h,c);}void drawLine(int x,int y,int xx,int yy,unsigned c){fillRect(std::min(x,xx),std::min(y,yy),abs(xx-x)+1,abs(yy-y)+1,c);}
 void setTextSize(unsigned n){size=n;}void setTextColor(unsigned,unsigned){}void setCursor(int a,int b){x=a;y=b;bounds(x,y,0,size*8);}
 void print(const char*s){assert(x+(int)strlen(s)*6*size<=w);words.emplace_back(s);}
};inline Display tft;
inline void drawHeader(const char*){}inline void clearBody(){}inline void drawFooter(const char*,const char*){}
constexpr unsigned TFT_RED=0xf800;constexpr int APP_APPS=1;inline int entered=-1;inline void enterApp(int app){entered=app;}
struct FS{size_t totalBytes(){return 320*1024;}size_t usedBytes(){return 24000;}};inline FS LittleFS;

inline bool usbInputHostMode(){return !hostPC;}
inline bool desktopClient=false;
inline bool desktopHasWindow(){return desktopClient;}

inline bool fileHeadroom=true, deferFileWork=false;
inline void (*queuedFileWork)(void*)=nullptr;
namespace boost { inline bool ioHeadroom(unsigned){return fileHeadroom;} inline int ioCore(){return 0;} }
constexpr int pdPASS=1;
inline void vTaskDelete(void*){}
inline int xTaskCreatePinnedToCore(void (*fn)(void*),const char*,int,void* arg,int,void*,int){if(deferFileWork)queuedFileWork=fn;else fn(arg);return pdPASS;}

inline bool testSd=false;inline const char* sdRoot="/sd";inline unsigned long long testIdentity=42;
inline const char* freslestSdRoot(){return sdRoot;}
inline bool freslestSdReadOnly(){return false;}
inline bool freslestSdMounted(){return testSd;}
inline bool freslestSdAcquire(){return testSd;}
inline void freslestSdRelease(){}
inline bool freslestSdVerify(uint64_t id){return testSd && id==testIdentity;}
struct PartyVolume{uint64_t total,free;bool mounted;bool readOnly=false;};
inline PartyVolume fres3Volume(unsigned v){return {0,0,v==0 || (v==1?testSd:hostUsb.state==UsbStorageState::Ready)};}
namespace party{inline uint64_t mediaIdentity(unsigned,bool){return testIdentity;}}

#include "../../freslest/src/freslest/storage_init.h"
#include "../../freslest/src/freslest/text_entry.h"
inline uint64_t freslestSdIdentity(){return testSd?testIdentity:0;}
inline SdInfo freslestSdInfo(){SdInfo s{};s.state=testSd?SdState::Ready:SdState::Absent;s.message=testSd?"SD ready":"SD missing";return s;}
inline bool freslestSdEject(){testSd=false;return true;}
inline bool freslestSdRetry(){return true;}
inline bool freslestSdProbing(){return false;}
inline uint64_t fres3LockedFree(unsigned){return 1ULL<<34;}
inline unsigned esp_random(){return 9;}
inline void vTaskDelay(int){}
inline std::string testTyped;
inline void textEntryBegin(const char*,const char*,unsigned,bool){}
inline TextEntryResult textEntryTakeResult(char *out,size_t cap){
    snprintf(out,cap,"%s",testTyped.c_str());return TextEntryResult::Accepted;
}
inline PartyVolume fres3Snapshot(unsigned i){return fres3Volume(i);}
