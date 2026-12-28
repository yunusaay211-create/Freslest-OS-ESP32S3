"""Fault-inject IDF 5.4 FatFs callbacks around the Arduino SD ownership code."""
from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parents[1]
src=(root/'components/arduino/libraries/SD/src/sd_diskio.cpp').read_text()
def section(start,end):
    return src[src.index(start):src.index(end,src.index(start)+1)]
test=r'''
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <atomic>
#include "storage_guard.h"
#define FF_VOLUMES 2
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 259
#define ESP_ERR_NO_MEM 257
#define STA_NOINIT 1
#define CARD_NONE 0
#define GO_IDLE_STATE 0
#define FR_OK 0
#define FR_NOT_READY 3
#define FF_MAX_SS 4096
#define FM_ANY 0
#define log_e(...) ((void)0)
using BYTE=unsigned char;
using esp_err_t=int;
using FRESULT=int;
using FATFS=int;
struct MKFS_PARM { int a,b,c,d,e; };
struct ardu_sdcard_t {int status,type,sectors;char *base_path;};
struct AcquireSPI{explicit AcquireSPI(ardu_sdcard_t*){}};
struct esp_vfs_fat_conf_t { const char *base_path,*fat_drive;size_t max_files; };
ardu_sdcard_t *s_cards[2]{};
int lastSdFault=0;
int registered=0,unregistered=0,formatted=0,result=0,regError=0;
FATFS fs=0;
bool attached=false;
void ff_diskio_register(int,void*){}
void sdTransaction(int,int,int,void*){}
int sdGetSectorsCount(int){return 123;}
int esp_vfs_fat_register(const char*,const char*,int,FATFS** out){
    if(regError)return regError;
    assert(!registered++);*out=&fs;return 0;
}
int esp_vfs_fat_register_cfg(const esp_vfs_fat_conf_t *c,FATFS** out){return esp_vfs_fat_register(c->base_path,c->fat_drive,c->max_files,out);}
int f_mount(FATFS *ptr,const char*,int){attached=ptr!=nullptr;return ptr?result:0;}
int f_mkfs(const char*,const MKFS_PARM*,void*,int){formatted++;return 13;}
int esp_vfs_fat_unregister_path(const char*){
    assert(!attached && "FATFS is still referenced by f_mount");
    assert(registered==1);registered--;unregistered++;return 0;
}
''' + section('uint8_t sdcard_uninit(', 'uint8_t sdcard_init(') + section('uint8_t sdcard_unmount(', 'uint32_t sdcard_num_sectors(') + r'''
int main(){
    for(int err:{13,1,3,17,0,259}){
        regError=err==259?err:0;result=err;unregistered=0;
        s_cards[0]=(ardu_sdcard_t*)calloc(1,sizeof(ardu_sdcard_t));
        assert(sdcard_mount(0,"/sd",6,false)==!err);
        sdcard_unmount(0);sdcard_uninit(0);
        assert(!formatted && !registered && !attached && unregistered==!regError);
    }
    assert(!sdcard_mount(255,"/sd",6,false)&&sdcard_unmount(255)&&sdcard_uninit(255));
    std::atomic<int> active{0};
    auto mount=[&](){for(unsigned i=0;i<1000;i++){
        storage::FatLifecycle hold;
        assert(++active==1);
        std::this_thread::yield();assert(--active==0);
    }};
    std::thread sd(mount),usb(mount);sd.join();usb.join();
    puts("PASS SD mount failure cleanup, VFS ownership, drive bounds, 2000 concurrent lifecycle entries");
}
'''
with tempfile.TemporaryDirectory() as td:
    exe=Path(td)/'lifetime'
    subprocess.run(['g++','-std=c++17','-pthread','-fsanitize=address,undefined','-g','-I'+str(root/'freslest/src/freslest'),'-x','c++','-','-o',exe],input=test,text=True,check=True)
    subprocess.run([exe],cwd=td,check=True)
