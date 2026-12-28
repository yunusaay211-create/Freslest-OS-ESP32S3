#include "storage_init.h"
#include "storage_guard.h"
#include "../../gfx.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include <sd_diskio.h>
#include <esp_partition.h>

namespace {
const char *status="Not mounted";
#ifndef FRESLEST_SD_ROOT
#define FRESLEST_SD_ROOT "/sd"
#endif
constexpr char sdRoot[]=FRESLEST_SD_ROOT;
portMUX_TYPE sdGate=portMUX_INITIALIZER_UNLOCKED;
SdInfo sd;
bool busReady=false, driverMounted=false;
uint64_t signature=0;
uint32_t lastProbe=0,interval=3000;
constexpr uint32_t speeds[]={20000000,10000000,4000000,1000000};
constexpr uint64_t uncertain=uint64_t(1)<<63;

uint64_t fingerprint(const uint8_t *data,unsigned n) {
  uint64_t id=14695981039346656037ULL;
  for(unsigned i=0;i<n;i++)id=(id^data[i])*1099511628211ULL;
  id&=~uncertain;
  return id?id:1;
}
uint64_t physicalIdentity() {
  uint8_t cid[16];
  return SD.readCID(cid)?fingerprint(cid,sizeof(cid)):0;
}
// A sector fingerprint is weaker than a CID. Never use it to authorize writes.
uint64_t readOnlyIdentity(){
  uint8_t sector[512];
  return SD.readRAW(sector,0)?(uncertain|fingerprint(sector,sizeof(sector))):0;
}
const char *mountError(int code){
  switch(code){
    case 3:return "No SD response. Check card and contacts.";
    case 13:return "No FAT16/FAT32 volume. Files kept.";
    case 17:case ESP_ERR_NO_MEM:return "SD: not enough memory";
    case ESP_ERR_INVALID_STATE:return "SD: VFS or SPI conflict";
    default:return "SD read failed. Check card and wiring.";
  }
}
void detach(){
  if(!driverMounted)return;
  storage::trace(sdRoot,sd.generation,"detach");
  {
    storage::FatLifecycle lifecycle;
    SD.end();
  }
  driverMounted=false;
  storage::trace(sdRoot,sd.generation,"detached");
}
void mountCard(){
  const uint32_t hz=speeds[sd.retries];
  storage::trace(sdRoot,sd.generation,"mount");
  {
    storage::FatLifecycle lifecycle;
    driverMounted=SD.begin(PIN_SD_CS,SPI,hz,sdRoot,6,false,true);
  }
  int err=driverMounted?0:sdcard_last_error();
  uint64_t id=0;
  if(driverMounted){
    // Probe one entry even when FatFs claims a successful mount.
    if(storage::probeRoot(sdRoot))err=1;
    else {
      for(unsigned attempt=0;attempt<3 && !id;++attempt){
        if(attempt)delay(20);
        id=physicalIdentity();
      }
      if(!id)id=readOnlyIdentity();
      if(!id)err=1;
    }
    if(!id)detach();
  }
  portENTER_CRITICAL(&sdGate);
  signature=id;
  sd.error=err;
  sd.clockHz=sdcard_clock_hz();
  interval=3000;
  if(id){
    if(!++sd.generation)++sd.generation;
    // The CID authenticates the physical medium. The low word identifies
    // this particular mount even if the same card returns.
    sd.identity=(id&0xffffffff00000000ULL)|sd.generation;
    sd.state=SdState::Ready;
    sd.message=(id&uncertain)?"SD read only":"SD ready";
  }else{
    sd.identity=0;
    sd.state=err==3?SdState::Absent:SdState::Error;
    sd.message=mountError(err);
    if(err==1 && sd.retries+1<sizeof(speeds)/sizeof(*speeds)){
      interval=500u<<sd.retries;
      ++sd.retries;
    }else if(err==3)sd.retries=0; // No detect pin: keep an idle insertion poll.
    else interval=0; // Unsupported FAT or exhausted retries: manual rescan.
  }
  portEXIT_CRITICAL(&sdGate);
  storage::trace(sdRoot,sd.generation,sd.message,err);
}
void invalidate(uint64_t expected){
  portENTER_CRITICAL(&sdGate);
  if(sd.identity==expected){
    sd.identity=0;
    sd.state=SdState::Absent;
    sd.error=3;
    sd.message="SD changed. Unsaved data may be lost.";
    sd.retries=0;interval=250;
  }
  portEXIT_CRITICAL(&sdGate);
}
void probe(void *) {
  const SdInfo old=freslestSdInfo();
  if(old.state==SdState::Ejecting){
    detach();
    portENTER_CRITICAL(&sdGate);
    sd.state=SdState::Ejected;sd.identity=0;
    sd.message="Safe to remove. OK reconnects.";
    sd.error=0;interval=0;
    portEXIT_CRITICAL(&sdGate);
  }else if(old.identity){
    uint64_t got=physicalIdentity();
    if(!got && (signature&uncertain))got=readOnlyIdentity();
    if(got!=signature){
      invalidate(old.identity);
      detach();
    }
  }else if(driverMounted){
    // A previous lease detected removal. Only now are its files closed.
    detach();
  }else mountCard();
  portENTER_CRITICAL(&sdGate);
  sd.probing=false;
  portEXIT_CRITICAL(&sdGate);
  vTaskDelete(nullptr);
}
bool schedule(uint32_t now,bool manual=false,bool eject=false){
  portENTER_CRITICAL(&sdGate);
  bool ok=busReady && !sd.probing && !sd.users &&
    (manual || (interval && now-lastProbe>=interval)) && (!eject || sd.identity);
  if(ok){
    lastProbe=now;
    sd.probing=true;
    if(manual)sd.retries=0;
    if(eject)sd.state=SdState::Ejecting;
    else if(!sd.identity && !driverMounted)sd.state=SdState::Mounting;
  }
  portEXIT_CRITICAL(&sdGate);
  if(!ok)return false;
  if(xTaskCreate(probe,"sdProbe",5120,nullptr,1,nullptr)!=pdPASS){
    portENTER_CRITICAL(&sdGate);
    sd.probing=false;
    sd.state=sd.identity?SdState::Ready:SdState::Error;
    sd.error=ESP_ERR_NO_MEM;sd.message="SD probe unavailable";
    interval=3000;
    portEXIT_CRITICAL(&sdGate);
    return false;
  }
  return true;
}
} // namespace

bool freslestStorageEnsure() {
  if(LittleFS.totalBytes() || LittleFS.begin(false,"/littlefs",10,"spiffs")){
    status="Ready";
    return true;
  }
  // An empty partition is not consent to format. Factory reset has its
  // own explicitly confirmed provisioning path.
  status=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"spiffs")
      ?"E102: ROM storage unreadable. Files kept.":"E101: ROM partition missing";
  Serial.printf("Storage: %s\n",status);
  return false;
}
const char *freslestStorageStatus(){return status;}

void freslestSdBegin(){
  if(!FL_HAS(SD) || busReady)return;
  if(FL_HAS(LCD)){
    pinMode(PIN_TFT_CS,OUTPUT);
    digitalWrite(PIN_TFT_CS,HIGH);
  }
  // GPIO0 shares the BOOT switch. Release it instead of driving it high.
  pinMode(PIN_SD_CS,OUTPUT_OPEN_DRAIN|PULLUP);
  digitalWrite(PIN_SD_CS,HIGH);
  busReady=SPI.begin(PIN_TFT_SCK,PIN_SD_MISO,PIN_TFT_MOSI);
  if(busReady)mountCard();
  else{
    sd.state=SdState::Error;sd.error=ESP_ERR_INVALID_STATE;sd.message=mountError(sd.error);
    storage::trace(sdRoot,0,sd.message,sd.error);
  }
  lastProbe=millis();
}
SdInfo freslestSdInfo(){
  portENTER_CRITICAL(&sdGate);
  SdInfo out=sd;
  portEXIT_CRITICAL(&sdGate);
  if(out.identity)out.clockHz=sdcard_clock_hz();
  return out;
}
uint64_t freslestSdIdentity(){
  portENTER_CRITICAL(&sdGate);
  uint64_t id=sd.state==SdState::Ready?sd.identity:0;
  portEXIT_CRITICAL(&sdGate);
  return id;
}
bool freslestSdMounted(){return freslestSdIdentity()!=0;}
bool freslestSdReadOnly(){return (freslestSdIdentity()&uncertain)!=0;}
bool freslestSdProbing(){return freslestSdInfo().probing;}
bool freslestSdBusy(){auto s=freslestSdInfo();return s.users || s.probing;}
bool freslestSdAcquire(){
  portENTER_CRITICAL(&sdGate);
  bool ok=sd.state==SdState::Ready && !sd.probing && sd.identity;
  if(ok)++sd.users;
  portEXIT_CRITICAL(&sdGate);
  return ok;
}
void freslestSdRelease(){
  portENTER_CRITICAL(&sdGate);
  if(sd.users)--sd.users;
  portEXIT_CRITICAL(&sdGate);
}
bool freslestSdVerify(uint64_t expected){
  if(!expected || !freslestSdAcquire())return false;
  bool valid=expected==freslestSdIdentity();
  if(valid){
    uint64_t got=(expected&uncertain)?readOnlyIdentity():physicalIdentity();
    if(got!=signature){invalidate(expected);valid=false;}
  }
  freslestSdRelease();
  return valid && expected==freslestSdIdentity();
}
void freslestSdPoll(uint32_t now){schedule(now);}
bool freslestSdEject(){return schedule(millis(),true,true);}
bool freslestSdRetry(){return schedule(millis(),true);}
const char *freslestSdRoot(){return sdRoot;}
