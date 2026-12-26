#include "fpm2_format.h"
#include "fpm_game_api.h"
#include "fpm_panel.h"
#include "../../gfx.h"
#include "../../usb_input.h"
#include "../../input.h"
#include <freslest_hid.h>
#include <esp_random.h>
#include <esp_cache.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <nvs.h>
#include <freertos/semphr.h>
#include <soc/soc.h>
#include <atomic>

extern const freslest_hid_snapshot_t &usbFrameInput();
extern uint8_t physicalPresses;
extern void gfxGameFrame(const uint16_t*);

namespace fpm2 {
static_assert(SOC_DROM_LOW==Dbus && SOC_IROM_LOW==Ibus && sizeof(void*)==4);
static fpm::Panel *owner;
static FpmGame game;
static FpmFrame step;
static uint8_t *memory;
static TaskHandle_t worker;
static SemaphoreHandle_t done;
static std::atomic<void (*)()> work;
static void renderer(void*) {
    for(;;){
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        auto fn=work.load();
        if(fn)fn();
        xSemaphoreGive(done);
        if(!fn){vTaskDelete(nullptr);return;}
    }
}
static void submit(void (*fn)()){work.store(fn);xTaskNotifyGive(worker);}
static void join(){xSemaphoreTake(done,portMAX_DELAY);}
static void stats(bool save){
    nvs_handle_t h;
    if(nvs_open("cardcraft",save?NVS_READWRITE:NVS_READONLY,&h)!=ESP_OK)return;
    if(save){
        nvs_set_u32(h,"best",game.best);
        nvs_set_i32(h,"splash",(int32_t)game.splash);
        nvs_set_u8(h,"fps1",game.fps!=0);
        nvs_commit(h);
    }else{
        int32_t splash=-1;uint8_t fps=0;
        nvs_get_u32(h,"best",&game.best);
        nvs_get_i32(h,"splash",&splash);game.splash=uint32_t(splash);
        nvs_get_u8(h,"fps1",&fps);game.fps=fps;
    }
    nvs_close(h);
}
bool active(){return owner!=nullptr;}
bool start(fpm::Panel *p) {
    Layout m;
    if(owner || !m.parse(p->native,p->image.size))return false;
    memory=(uint8_t*)heap_caps_aligned_alloc(64,m.ram,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!memory)return false;
    auto base=uint32_t(memory);
    // ESP32-S3 uses a common external-memory MMU table. Use the instruction
    // alias for calls and the writable data alias for relocation and BSS.
    auto exec=base-Dbus+Ibus;
    if(!m.load(p->native,memory,base) ||
       esp_cache_msync(memory,m.code,ESP_CACHE_MSYNC_FLAG_DIR_C2M|ESP_CACHE_MSYNC_FLAG_TYPE_DATA)!=ESP_OK ||
       esp_cache_msync((void*)exec,m.code,ESP_CACHE_MSYNC_FLAG_DIR_M2C|ESP_CACHE_MSYNC_FLAG_TYPE_INST)!=ESP_OK){
        free(memory);memory=nullptr;return false;
    }
    step=(FpmFrame)(exec+m.entry);
    game={};game.splash=UINT32_MAX;stats(false);
    game.now=[](){return uint32_t(esp_timer_get_time());};
    game.random32=esp_random;game.format=snprintf;
    game.copy=memcpy;game.fill=memset;game.move=memmove;game.length=strlen;
    if(!done)done=xSemaphoreCreateBinary();
    worker=nullptr;
    if(done && heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>24576 &&
       xTaskCreatePinnedToCore(renderer,"FPM render",7168,nullptr,2,&worker,1-xPortGetCoreID())==pdPASS){
        game.start=submit;game.join=join;
    }else worker=nullptr;
    owner=p;tft.fillScreen(0);gfxInvalidate();
    return true;
}
void tick(){
    const auto &s=usbFrameInput();
    memcpy(game.keys,s.keys,32);memcpy(game.pressed,s.pressed,32);
    game.dx=s.dx;game.dy=s.dy;game.mouse=s.mouse_buttons;game.click=s.mouse_pressed;
    game.pad=inputPhysicalHeld();game.edges=physicalPresses;
    usbPointer.visible=false;
    if(!freslest_hid_key(game.pressed,0x43) && step(&game) && game.frame){
        gfxGameFrame(game.frame);return;
    }
    if(worker){submit(nullptr);join();worker=nullptr;}
    stats(true);
    step=nullptr;game={};free(memory);memory=nullptr;
    auto p=owner;owner=nullptr;
    p->paint(p==&fpm::files);gfxInvalidate();
}
}
