#include <initializer_list>
#include "nes_pacing.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
int main(){
    for(unsigned interval:{16000u,50000u,64000u,92000u,125000u}){
        NesPacing pace;
        unsigned start=UINT32_MAX-40000,previous=start,old=0,ticks=0,draws=0;
        pace.reset(start);
        for(unsigned elapsed=interval; elapsed<=60000000; elapsed+=interval){
            unsigned now=start+elapsed;
            unsigned before=(now-previous)/16667;
            if(before>3){before=3;previous=now;}else previous+=before*16667;
            old+=before;
            unsigned frames=pace.due(now);assert(frames<=8);
            ticks+=frames;draws+=frames!=0;
            assert(ticks==uint64_t(elapsed)*60/1000000);
        }
        assert(!pace.lost && ticks>=old);
        printf("%u us loop: before %u, after %u emulation ticks, %u requested draws\n",interval,old,ticks,draws);
    }
    NesPacing p;p.reset(0);
    assert(p.due(1000000)==8 && p.lost==48 && p.due(1000000)==4 && p.due(1000000)==0);
    p.reset(100);assert(!p.lost&&!p.due(100));
}
