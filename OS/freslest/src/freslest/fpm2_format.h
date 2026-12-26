#pragma once
#include "fpm2.h"
namespace fpm2 {
constexpr uint32_t Dbus=0x3c000000,Ibus=0x42000000;
struct Layout {
    uint32_t code,init,ram,entry,fixups;
    bool parse(const uint8_t *b,size_t n){
        if(!valid(b,n))return false;
        code=fpm::word(b+212);auto data=fpm::word(b+216),bss=fpm::word(b+220);
        entry=fpm::word(b+224);fixups=fpm::word(b+228);
        if(!code || ((code|data|bss)&63) || entry>=code || (entry&3) ||
            uint64_t(code)+data+bss>0x2000000u ||
            288ull+code+data+4ull*fixups+fpm::word(b+232)!=n)return false;
        init=code+data;ram=init+bss;
        return true;
    }
    bool load(const uint8_t *b,uint8_t *dst,uint32_t base)const{
        if(base<Dbus || base-Dbus>0x2000000u-ram || (base&63))return false;
        memcpy(dst,b+256,init);memset(dst+init,0,ram-init);
        uint32_t last=0;
        for(uint32_t i=0;i<fixups;++i){
            auto off=fpm::word(b+256+init+i*4);
            if(off>=init || (off&3) || (i&&off<=last))return false;
            last=off;
            auto x=fpm::word(dst+off);
            if(x-Dbus>ram && x-Ibus>=code)return false;
            x+=base-Dbus;
            memcpy(dst+off,&x,4);
        }
        return true;
    }
};
}
