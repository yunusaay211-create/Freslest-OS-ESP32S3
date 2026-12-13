"""Run production factory reset with volatile NVS, flash arrays and a private test directory."""
from pathlib import Path
import os, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
src=(root/'OS/freslest/src/freslest/factory_reset.cpp').read_text()
code=src[src.index('namespace {'):].replace('"/fl-reset','"./fl-reset')
platform=r'''
#include <cassert>
#include "fl_board.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>
using esp_err_t=int;
using esp_partition_subtype_t=int;
using nvs_iterator_t=void*;
using nvs_handle_t=std::string;
constexpr int ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_ERR_INVALID_STATE=2,ESP_FAIL=3,ESP_ERR_INVALID_VERSION=4,ESP_ERR_INVALID_CRC=5;
constexpr int ESP_PARTITION_TYPE_DATA=1,ESP_PARTITION_SUBTYPE_DATA_NVS=2,ESP_PARTITION_SUBTYPE_DATA_SPIFFS=0x82;
constexpr int NVS_READONLY=0,NVS_READWRITE=1,NVS_TYPE_ANY=0,esp_flash_default_chip=1;
constexpr char NVS_DEFAULT_PART_NAME[]="nvs";
const unsigned char guideStart[]="factory readme";
const unsigned char *guideEnd=guideStart+sizeof(guideStart)-1;
struct esp_partition_t{size_t address,size;int flash_chip=1;bool readonly=false;size_t erase_size=4096;};
esp_partition_t board{0x12000,4096},preferences{0x9000,0x6000},files{0xdb0000,0x50000},saves{0xe00000,0x200000};
bool ready=true,layout=true,mounted=false,commitOK=true;
unsigned erases=0,failAt=0;
struct Reboot{};
void esp_restart(){throw Reboot{};}
bool freslest_ota_ready(){return ready;}
bool freslest_ota_layout_valid(){return layout;}
void vTaskDelay(int n){assert(n==1);}
const esp_partition_t *esp_partition_find_first(int type,int subtype,const char *name){
 assert(type==ESP_PARTITION_TYPE_DATA);
 if(subtype==ESP_PARTITION_SUBTYPE_DATA_NVS&&!strcmp(name,"nvs"))return &preferences;
 if(subtype==ESP_PARTITION_SUBTYPE_DATA_SPIFFS&&!strcmp(name,"spiffs"))return &files;
 if(subtype==FB_SUBTYPE&&!strcmp(name,FB_NAME))return &board;
 if(subtype==0x40&&!strcmp(name,"saves"))return &saves;
 return nullptr;
}
std::vector<unsigned char> flash(1<<24,0x55);
int esp_partition_erase_range(const esp_partition_t *p,size_t start,size_t n){
 assert((p==&board||p==&files||p==&saves)&&start+n<=p->size&&!mounted);
 if(++erases==failAt)return ESP_FAIL;
 memset(&flash[p->address+start],0xff,n);return ESP_OK;
}
int esp_partition_read_raw(const esp_partition_t *p,size_t start,void *b,size_t n){
 assert(start+n<=p->size);memcpy(b,&flash[p->address+start],n);return ESP_OK;
}
struct esp_vfs_littlefs_conf_t{const char *base_path;const esp_partition_t *partition;bool read_only;};
bool esp_littlefs_partition_mounted(const esp_partition_t *p){assert(p==&files);return mounted;}
int esp_littlefs_format_partition(const esp_partition_t *p){
 assert(p==&files&&!mounted);
 std::filesystem::remove_all("./fl-reset");
 std::filesystem::create_directory("./fl-reset");return ESP_OK;
}
int esp_vfs_littlefs_register(esp_vfs_littlefs_conf_t *c){
 assert(c->partition==&files&&!strcmp(c->base_path,"./fl-reset")&&!mounted);mounted=true;return ESP_OK;
}
int esp_vfs_littlefs_unregister_partition(const esp_partition_t *p){assert(p==&files&&mounted);mounted=false;return ESP_OK;}
using Store=std::map<std::string,std::map<std::string,uint32_t>>;
Store committed,working;
int nvs_open(const char *ns,int mode,nvs_handle_t *h){
 *h=ns;working=committed;return mode||committed.count(ns)?ESP_OK:ESP_ERR_NVS_NOT_FOUND;
}
int nvs_get_u32(nvs_handle_t h,const char *key,uint32_t *v){
 if(!committed[h].count(key))return ESP_ERR_NVS_NOT_FOUND;
 *v=committed[h][key];return ESP_OK;
}
int nvs_set_u32(nvs_handle_t h,const char *key,uint32_t v){working[h][key]=v;return ESP_OK;}
int nvs_erase_key(nvs_handle_t h,const char *key){working[h].erase(key);return ESP_OK;}
int nvs_entry_find(const char*,const char *ns,int,nvs_iterator_t*){
 return committed.count(ns)&&!committed[ns].empty()?ESP_OK:ESP_ERR_NVS_NOT_FOUND;
}
void nvs_release_iterator(nvs_iterator_t){}
int nvs_erase_all(nvs_handle_t h){working[h].clear();return ESP_OK;}
int nvs_commit(nvs_handle_t){if(!commitOK)return ESP_FAIL;committed=working;return ESP_OK;}
void nvs_close(nvs_handle_t){}
'''
test=r'''
int main(){
 for(auto ns:userNamespaces)committed[ns]["user"]=7;
 for(auto ns:{"fl_update","calibration","unknown"})committed[ns]["retain"]=9;
 assert(factoryResetResume()==ESP_OK&&!erases);
 ready=false;assert(factoryResetRequest()!=ESP_OK);ready=true;
 board.address++;assert(factoryResetRequest()!=ESP_OK);board.address--;
 files.address++;assert(factoryResetRequest()!=ESP_OK);files.address--;
 commitOK=false;assert(factoryResetRequest()!=ESP_OK);commitOK=true;
 assert(!committed.count("fl_reset")&&!erases);
 assert(factoryResetRequest()==ESP_OK&&committed["fl_reset"]["pending"]&&!erases);
 mounted=true;assert(factoryResetResume()!=ESP_OK&&!erases);mounted=false;
 layout=false;assert(factoryResetResume()!=ESP_OK&&!erases);layout=true;
 failAt=7;assert(factoryResetResume()!=ESP_OK&&committed["fl_reset"]["pending"]);
 assert(committed["fl_setup"]["user"]==7);
 commitOK=false;assert(factoryResetResume()!=ESP_OK&&committed["fl_reset"]["pending"]);commitOK=true;
 try{factoryResetResume();assert(false);}catch(Reboot&){}
 for(auto ns:userNamespaces)assert(committed[ns].empty());
 for(auto ns:{"fl_update","calibration","unknown"})assert(committed[ns]["retain"]==9);
 assert(!committed["fl_reset"].count("pending")&&!mounted);
 for(unsigned i=0;i<flash.size();++i)assert(flash[i]==(i<files.address && (i<board.address || i>=board.address+board.size)?0x55:0xff));
 assert(std::filesystem::exists("./fl-reset/games/nes/PUT_NES_ROMS_HERE.txt"));
 unsigned before=erases;assert(factoryResetResume()==0&&erases==before);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/'reset.cpp'
    path.write_text(platform+code+test)
    exe=path.with_suffix('')
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fno-pie','-no-pie',
                    '-fsanitize=address,undefined','-I'+str(root/'common/board'),path,'-o',exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
print('PASS reset intent, interrupted wipe, retry, remount, namespace and flash boundaries')
