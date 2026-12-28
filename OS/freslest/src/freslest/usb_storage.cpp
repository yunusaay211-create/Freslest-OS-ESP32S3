#include "usb_storage.h"
#include <cstdio>
#include <cstring>
#ifdef FRESLEST_USB_STORAGE_HOST_TEST
#include "usb_storage_host_platform.h"
#else
#include "../../usb_input.h"
#include <freslest_hid.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <usb/msc_host.h>
#include <usb/msc_host_vfs.h>
#include <usb/usb_host.h>
#endif
#include "storage_guard.h"
namespace {
enum CommandType { Connect, Remove, Retry, Eject };
struct Command {
  CommandType type;
  uint8_t address;
  msc_host_device_handle_t handle;
  uint32_t ticket=0;
};
QueueHandle_t events;
SemaphoreHandle_t filesystem;
msc_host_device_handle_t device,visibleDevice;
msc_host_vfs_handle_t volume;
uint8_t address;
bool started,sleeping,installing;
UsbStorageInfo info;
portMUX_TYPE stateLock=portMUX_INITIALIZER_UNLOCKED;
uint32_t disconnects;
int64_t retryAt;
constexpr unsigned maxRetries=3;

// A state snapshot is the only information shared with readers. Never call
// VFS/USB or block on a queue while holding this short critical section.
void setInfo(UsbStorageState state,const char *message,int error=0){
  info.state=state;info.error=error;++info.revision;
  if(state==UsbStorageState::Absent || state==UsbStorageState::Ejected){
    info.bytes=0;info.readOnly=false;info.vendor=info.product=info.retries=0;
  }
  size_t len=strnlen(message,sizeof(info.message)-1);
  memcpy(info.message,message,len);info.message[len]=0;
}
void publish(UsbStorageState state,const char *message,int error=0){
  portENTER_CRITICAL(&stateLock);
  setInfo(state,message,error);
  portEXIT_CRITICAL(&stateLock);
}
bool gone(uint32_t token){
  portENTER_CRITICAL(&stateLock);
  bool changed=disconnects!=token;
  portEXIT_CRITICAL(&stateLock);
  return changed;
}
bool unmount(){
  if(volume||device)storage::trace("/usb",usbStorageInfo().revision,"detach");
  if(volume){
    storage::FatLifecycle lifecycle;
    auto err=msc_host_vfs_unregister(volume);
    if(err!=ESP_OK){publish(UsbStorageState::Error,"USB VFS release failed",err);return false;}
    volume=nullptr;
  }
  portENTER_CRITICAL(&stateLock);visibleDevice=nullptr;portEXIT_CRITICAL(&stateLock);
  if(device){
    auto err=msc_host_uninstall_device(device);
    if(err!=ESP_OK){publish(UsbStorageState::Error,"USB device release failed",err);return false;}
    device=nullptr;
    storage::trace("/usb",usbStorageInfo().revision,"detached");
  }
  return true;
}
void callback(const msc_host_event_t *event,void*){
  Command cmd{};
  if(event->event==msc_host_event_t::MSC_DEVICE_CONNECTED){
    cmd.type=Connect;cmd.address=event->device.address;
  }else if(event->event==msc_host_event_t::MSC_DEVICE_DISCONNECTED){
    cmd.type=Remove;cmd.handle=event->device.handle;
    portENTER_CRITICAL(&stateLock);
    bool active=installing||(visibleDevice && visibleDevice==cmd.handle);
    if(active){
      cmd.ticket=++disconnects;
      setInfo(UsbStorageState::Absent,"USB removed. Unsaved data may be lost.");
    }
    portEXIT_CRITICAL(&stateLock);
    if(!active)return;
  }else return;
  // Queue saturation is recovered by the worker's presence check. In
  // particular it must never change REMOVED back to an accessible state.
  xQueueSend(events,&cmd,0);
}
void mount(unsigned retry=0){
  portENTER_CRITICAL(&stateLock);
  uint32_t token=disconnects;
  installing=true;info.retries=retry;
  setInfo(UsbStorageState::Mounting,"Reading USB drive...");
  portEXIT_CRITICAL(&stateLock);
  retryAt=0;
  storage::trace("/usb",usbStorageInfo().revision,"mount");
  esp_err_t err=msc_host_install_device(address,&device);
  portENTER_CRITICAL(&stateLock);
  installing=false;visibleDevice=device;
  portEXIT_CRITICAL(&stateLock);
  if(gone(token)){unmount();address=0;return;}
  msc_host_device_info_t desc{};
  const char *failure="USB enumeration failed. Check power and cable.";
  bool transient=true;
  if(err==ESP_OK){
    err=msc_host_get_device_info(device,&desc);
    if(err==ESP_OK && (!desc.sector_count || !desc.sector_size || desc.sector_size>4096))
      err=ESP_ERR_NOT_SUPPORTED;
    if(err!=ESP_OK)failure="USB geometry unavailable or unsupported";
  }
  if(err==ESP_OK && !gone(token)){
    esp_vfs_fat_mount_config_t cfg{};
    cfg.format_if_mount_failed=false;cfg.max_files=3;
    storage::FatLifecycle lifecycle;
    err=msc_host_vfs_register(device,usbStorageRoot(),&cfg,&volume);
    if(err!=ESP_OK || !volume){
      const int fr=msc_host_vfs_get_last_mount_result();
      if(err==ESP_ERR_MSC_MOUNT_FAILED || err==ESP_OK)err=fr?fr:EIO;
      transient=fr==1 || fr==3;
      failure=fr==13?"No FAT16/FAT32 volume. Files kept.":"USB FAT/VFS mount failed. OK retries.";
    }
  }
  if(err==ESP_OK && !gone(token)){
    err=storage::probeRoot(usbStorageRoot());
    if(err)failure="USB root unreadable. Files kept.";
  }
  if(err!=ESP_OK && volume){
    storage::FatLifecycle lifecycle;
    if(msc_host_vfs_unregister(volume)==ESP_OK)volume=nullptr;
  }
  const bool readOnly=volume && msc_host_vfs_read_only(volume);
  portENTER_CRITICAL(&stateLock);
  if(disconnects==token){
    info.readOnly=readOnly;
    info.vendor=desc.idVendor;info.product=desc.idProduct;
    info.bytes=uint64_t(desc.sector_count)*desc.sector_size;
    if(!err)setInfo(UsbStorageState::Ready,readOnly?"USB read only":"FAT USB drive ready");
    else setInfo(UsbStorageState::Error,failure,err);
  }
  portEXIT_CRITICAL(&stateLock);
  if(gone(token)){unmount();address=0;return;}
  if(err && transient && retry<maxRetries && err!=ESP_ERR_NOT_SUPPORTED)
    retryAt=esp_timer_get_time()+(500000LL<<retry);
  storage::trace("/usb",usbStorageInfo().revision,err?failure:"ready",err);
}
void process(const Command &cmd){
  xSemaphoreTake(filesystem,portMAX_DELAY);
  const auto current=usbStorageInfo();
  if(!sleeping){
    if(cmd.type==Connect){
      // One volume, LUN 0. Ignore repeat notifications while it is live.
      if(cmd.address && (!address || current.state==UsbStorageState::Ejected)){
        address=cmd.address;mount();
      }
    }else if(cmd.type==Remove){
      if(!cmd.handle || (cmd.handle==device && !gone(cmd.ticket))){
        retryAt=0;
        if(unmount()){
          address=0;
          if(current.state!=UsbStorageState::Absent)
            publish(UsbStorageState::Absent,"USB removed. Unsaved data may be lost.");
        }
      }
    }else if(cmd.ticket==current.revision){
      retryAt=0;
      if(cmd.type==Eject && current.state==UsbStorageState::Ejecting){
        if(unmount())publish(UsbStorageState::Ejected,"Safe to remove. OK reconnects.");
      }else if(cmd.type==Retry && address && unmount()){
        mount(cmd.address);
      }
    }
  }
  xSemaphoreGive(filesystem);
}

void checkPresence(){
  auto snapshot=usbStorageInfo();
  if(address && snapshot.state==UsbStorageState::Absent)process({Remove,0,nullptr});
  uint8_t list[16];int count=0;
  if(usb_host_device_addr_list_fill(sizeof(list),list,&count)!=ESP_OK)return;
  if(address){
    for(int i=0;i<count;i++)if(list[i]==address)return;
    process({Remove,0,nullptr});
  }
  // IDF sends NEW_DEV only to already registered clients. Enumerate existing
  // addresses as well, and inspect interfaces before claiming a device.
  bool unsupported=false;
  for(int i=0;i<count;i++){
    auto result=msc_host_probe_device(list[i]);
    if(result==ESP_OK){process({Connect,list[i],nullptr});return;}
    unsupported|=result==ESP_ERR_NOT_SUPPORTED;
  }
  if(unsupported && snapshot.error!=ESP_ERR_NOT_SUPPORTED)
    publish(UsbStorageState::Absent,"Unsupported USB. Use MSC SCSI/BOT, LUN 0.",ESP_ERR_NOT_SUPPORTED);
  if(!unsupported && snapshot.error==ESP_ERR_NOT_SUPPORTED)
    publish(UsbStorageState::Absent,"No USB drive. Check OTG cable and VBUS.");
}
void tick(int64_t now){
  auto snapshot=usbStorageInfo();
  if(retryAt && now>=retryAt && address && snapshot.state==UsbStorageState::Error)
    process({Retry,uint8_t(snapshot.retries+1),nullptr,snapshot.revision});
}
void worker(void*){
  int64_t lastCheck=0;
  for(;;){
    Command cmd{};
    if(xQueueReceive(events,&cmd,pdMS_TO_TICKS(100))==pdTRUE){
      if(cmd.type==Connect)vTaskDelay(pdMS_TO_TICKS(60));
      if(cmd.type==Retry && !address)checkPresence();else process(cmd);
    }
    int64_t now=esp_timer_get_time();
    if(now-lastCheck>=500000){lastCheck=now;checkPresence();}
    tick(now);
  }
}
bool request(CommandType type){
  if(!started||xSemaphoreTake(filesystem,0)!=pdTRUE)return false;
  auto prev=usbStorageInfo();
  bool eject=type==Eject;
  bool ok=!sleeping && (eject?(prev.state==UsbStorageState::Ready||prev.state==UsbStorageState::Error):
    (prev.state==UsbStorageState::Error||prev.state==UsbStorageState::Ejected||prev.state==UsbStorageState::Absent));
  if(ok){
    portENTER_CRITICAL(&stateLock);
    ok=prev.revision==info.revision;
    if(ok && eject)setInfo(UsbStorageState::Ejecting,"Removing USB drive...");
    uint32_t ticket=info.revision;
    portEXIT_CRITICAL(&stateLock);
    if(ok){
      Command cmd{type,0,nullptr,ticket};
      ok=xQueueSend(events,&cmd,0)==pdTRUE;
      if(!ok && eject){
        portENTER_CRITICAL(&stateLock);
        if(info.revision==ticket)info=prev;
        portEXIT_CRITICAL(&stateLock);
      }
    }
  }
  xSemaphoreGive(filesystem);
  return ok;
}
}
bool usbStorageBegin(){
  if(started)return true;
  if(!usbInputHostMode()){publish(UsbStorageState::Disabled,"USB device mode. Switch to USB host to use a drive.");return false;}
  if(!freslest_hid_start()){publish(UsbStorageState::Disabled,"USB host unavailable. Reopen after a restart.");return false;}
  filesystem=xSemaphoreCreateMutex();events=xQueueCreate(8,sizeof(Command));
  if(!filesystem||!events)goto fail;
  publish(UsbStorageState::Absent,"Connect a FAT16/FAT32 USB drive to USB/OTG.");
  {
    msc_host_driver_config_t cfg{};cfg.create_backround_task=true;cfg.task_priority=4;
    cfg.stack_size=4096;cfg.core_id=0;cfg.callback=callback;
    if(msc_host_install(&cfg)!=ESP_OK)goto fail;
    if(xTaskCreatePinnedToCore(worker,"usb_disk",6144,nullptr,3,nullptr,0)!=pdPASS){msc_host_uninstall();goto fail;}
  }
  started=true;return true;
fail:
  if(events){vQueueDelete(events);events=nullptr;}
  if(filesystem){vSemaphoreDelete(filesystem);filesystem=nullptr;}
  publish(UsbStorageState::Disabled,"USB storage unavailable. Restart and try again.");return false;
}
UsbStorageInfo usbStorageInfo(){
  portENTER_CRITICAL(&stateLock);UsbStorageInfo snapshot=info;portEXIT_CRITICAL(&stateLock);return snapshot;
}
#ifndef FRESLEST_USB_ROOT
#define FRESLEST_USB_ROOT "/usb"
#endif
const char *usbStorageRoot(){return FRESLEST_USB_ROOT;}
bool usbStorageRetry(){return request(Retry);}
bool usbStorageEject(){return request(Eject);}
bool usbStorageLock(){
  if(!filesystem||usbStorageInfo().state!=UsbStorageState::Ready||xSemaphoreTake(filesystem,0)!=pdTRUE)return false;
  portENTER_CRITICAL(&stateLock);
  bool valid=info.state==UsbStorageState::Ready;
  info.busy=valid;
  portEXIT_CRITICAL(&stateLock);
  if(valid)return true;
  xSemaphoreGive(filesystem);return false;
}
void usbStorageUnlock(){
  portENTER_CRITICAL(&stateLock);info.busy=false;portEXIT_CRITICAL(&stateLock);
  xSemaphoreGive(filesystem);
}
bool usbStoragePrepareSleep(){
  if(!started)return true;
  if(xSemaphoreTake(filesystem,0)!=pdTRUE)return false;
  bool safe=!device&&!volume&&!address&&!usbStorageInfo().present();
  if(safe)sleeping=true;
  xSemaphoreGive(filesystem);return safe;
}
