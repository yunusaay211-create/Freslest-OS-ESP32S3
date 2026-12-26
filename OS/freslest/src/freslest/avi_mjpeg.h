#pragma once
#include <cstdio>
#include <cstdint>
#include "tjpgd.h"

// Single-video-stream RIFF AVI with baseline JPEG frames. No FSV assumptions.
// Reader owns no file handle. The caller must keep both file and media lease alive.
namespace mjpeg {
constexpr uint32_t MaxFrame=192*1024;
struct Reader {
    FILE *file;
    uint32_t start,end,pos,frames,index,width,height,rate,scale;
    bool open(FILE *source);
    bool next(uint8_t *buffer,uint32_t &bytes);
    uint32_t due(uint64_t us) const {
        return uint32_t((us*rate)/(uint64_t(scale)*1000000));
    }
};
struct Image {
    uint16_t *pixels;
    unsigned sw,sh,w,h;
    uint16_t x[641],y[641];
    const uint8_t *source;
    size_t left;
    JDEC decoder;
    alignas(4) uint8_t pool[TJPGD_WORKSPACE_SIZE];
    void fit(unsigned width,unsigned height,unsigned availW,unsigned availH);
    bool decode(const uint8_t *jpeg,size_t size);
};
}
