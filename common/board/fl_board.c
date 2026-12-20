// SPDX-License-Identifier: MIT
#include "fl_board.h"
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <esp_partition.h>
#include <esp_flash.h>
#include <esp_rom_crc.h>

_Static_assert(sizeof(fl_board_t)==48 && offsetof(fl_board_t,crc)==44,"Installer ABI");
static fl_board_t current=FL_BOARD_DEFAULT;
static bool loaded;
const fl_board_t *fl_board(void) { return &current; }

static bool required(const fl_board_t *b, unsigned i) {
    unsigned e=b->enabled;
    if(i<FP_MISO)return e&(FB_LCD|FB_SD);
    if(i<FP_TFT_CS)return e&FB_SD;
    if(i<FP_D0)return e&FB_LCD;
    if(i<FP_RX) {
        static const uint8_t mask[]={255,0x92,0x92,0xfe};
        return (e&FB_VGA) && (i>=FP_HS || (mask[b->wiring] & (1u<<(i-FP_D0))));
    }
    if(i<FP_PWM)return e&FB_DF;
    if(i<=FP_BAT)return e&(FB_PWM<<(i-FP_PWM));
    return true;
}
static bool valid(const fl_board_t *b) {
    if(memcmp(b->magic,"FLGP",4) || b->version!=1 || b->size!=sizeof(*b) ||
       b->reserved || !b->install_id || b->wiring>=4 || (b->enabled&128) ||
       (b->primary!=0 && b->primary!=2) || !(b->enabled&(b->primary?FB_VGA:FB_LCD)) ||
       b->crc!=esp_rom_crc32_le(0,(const uint8_t *)b,offsetof(fl_board_t,crc)))return false;
    // DC, RST and BL are inactive during VGA. All other live lines must be unique.
    uint64_t lcd=0,vga=0;
    for(unsigned i=0;i<FP_COUNT;i++){
        int p=b->gpio[i];
        if(!required(b,i)){ if(p!=-1)return false; continue; }
        if(p<0 || p>48 || (p>=19 && p<=20) || (p>=22 && p<=37) ||
           (p>=43 && p<=45) || (p==46 && i!=FP_MISO && i!=FP_RX) ||
           (i==FP_BAT && (p<1 || p>10)) ||
           ((i==FP_OK || i==FP_BACK) && p>21))return false;
        uint64_t bit=1ULL<<p;
        if(i<FP_D0 || i>FP_VS){ if(lcd&bit)return false; lcd|=bit; }
        if(i<FP_DC || i>FP_BL){ if(vga&bit)return false; vga|=bit; }
    }
    return true;
}
void fl_board_boot(void) {
    if(loaded)return;
    loaded=true;
    const esp_partition_t *p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,FB_SUBTYPE,FB_NAME);
    fl_board_t candidate;
    if(p && p->flash_chip==esp_flash_default_chip && p->address==FB_ADDRESS &&
       p->size==FB_SECTOR && p->erase_size==FB_SECTOR &&
       esp_partition_read(p,0,&candidate,sizeof(candidate))==ESP_OK && valid(&candidate))
        current=candidate;
    // Missing, corrupt, obsolete and erased records use the original safe map.
}
