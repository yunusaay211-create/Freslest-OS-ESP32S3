#pragma once
#include <stdint.h>

// Nofrendo uses 60 Hz. Keep fractional frames and catch up across slow SPI
// transfers without asking the PPU to draw frames that cannot be presented.
struct NesPacing {
    uint32_t lastUs=0, phase=0, lost=0;
    void reset(uint32_t now) { lastUs=now; phase=lost=0; }
    unsigned due(uint32_t now) {
        const uint32_t dt=now-lastUs;
        lastUs=now; // unsigned subtraction also covers a micros() wrap
        uint64_t total=phase+uint64_t(dt)*60;
        unsigned frames=total/1000000;
        phase=total%1000000;
        // Keep up to eight ticks per loop and a further four in reserve.
        // Beyond that, resync after a stall instead of flooding the PCM ring.
        if(frames>12){lost+=frames-12;frames=12;}
        if(frames>8){phase+=(frames-8)*1000000;return 8;}
        return frames;
    }
};
