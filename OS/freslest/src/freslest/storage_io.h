#pragma once
#include "terminal_io.h"
#include <atomic>
#ifndef FRESLEST_FILES_HOST_TEST
#include "storage_init.h"
#include "usb_storage.h"
#include "frestore.h"
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif
#ifndef FRESLEST_INTERNAL_ROOT
#define FRESLEST_INTERNAL_ROOT "/littlefs"
#endif

namespace storage {
inline const char *path(int v){
    return v==0?FRESLEST_INTERNAL_ROOT:v==1?freslestSdRoot():usbStorageRoot();
}
inline uint64_t generation(int v){
    return v==1?freslestSdIdentity():v==2?usbStorageInfo().revision:1;
}
// All callers use non-blocking volume leases, which may be held together.
// A copy owns both until its temporary file has been closed or removed.
struct Mounts {
    termfs::Request &req;
    const std::atomic<bool> &cancel;
    void (*output)(const char*);
    bool held[3]{};
    bool mounted(int v){return fres3Volume(v).mounted;}
    bool acquire(int v){
        if(v<0||held[v])return true;
        return held[v]=v==0?mounted(0):v==1?freslestSdAcquire():usbStorageLock();
    }
    bool writable(int v){return v==1?!freslestSdReadOnly():v!=2||!usbStorageInfo().readOnly;}
    uint64_t freeBytes(int v){return fres3LockedFree(v);}
    bool valid(int v){
        if(v<0)return true;
        if(!held[v])return false;
        if(v==1)return freslestSdVerify(req.media[1]);
        if(v==2){
            auto usb=usbStorageInfo();
            return usb.state==UsbStorageState::Ready && usb.revision==req.media[2];
        }
        return true;
    }
    int poll(int a,int b){
        vTaskDelay(1);
        return cancel.load()?ECANCELED:!valid(a)||(b!=a&&!valid(b))?ENODEV:0;
    }
    const char *root(int v){return path(v);}
    unsigned nonce(){return esp_random();}
    void emit(const char *s){if(output)output(s);}
    ~Mounts(){if(held[2])usbStorageUnlock();if(held[1])freslestSdRelease();}
};
inline int run(termfs::Request &req,const std::atomic<bool> &cancel,void(*output)(const char*)=nullptr){
    Mounts mounts{req,cancel,output};
    return termfs::execute(req,mounts);
}
}
