#pragma once
#include <stddef.h>
#include <stdint.h>
struct FpmGame {
    uint32_t (*now)();
    uint32_t (*random32)();
    int (*format)(char*,size_t,const char*,...);
    void *(*copy)(void*,const void*,size_t);
    void *(*fill)(void*,int,size_t);
    void *(*move)(void*,const void*,size_t);
    size_t (*length)(const char*);
    void (*start)(void (*)());
    void (*join)();
    uint32_t best, splash, fps;
    uint8_t keys[32], pressed[32];
    int16_t dx,dy;
    uint8_t mouse, click, pad, edges;
    const uint16_t *frame;
};
using FpmFrame=bool (*)(FpmGame*);
