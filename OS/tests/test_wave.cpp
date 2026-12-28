#include "wave_pcm.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <vector>
#include <initializer_list>
// Synthetic input buffers exercise parsing and sample counts only.
static FILE *fixture(unsigned channels,unsigned bits,unsigned rate,unsigned format,int trim){
    std::vector<uint8_t> v;
    auto word=[&](unsigned x){v.push_back(x);v.push_back(x>>8);};
    auto number=[&](unsigned x){word(x);word(x>>16);};
    auto id=[&](const char *name){v.insert(v.end(),name,name+4);};
    unsigned unit=channels*bits/8;
    id("RIFF");number(46+unit*rate);id("WAVE");id("JUNK");number(1);word(0);
    id("fmt ");number(16);word(format);word(channels);number(rate);number(rate*unit);word(unit);word(bits);
    id("data");number(unit*rate);
    v.resize(v.size()+unit*rate,0x33);
    FILE *f=tmpfile();assert(f);assert(fwrite(v.data(),1,v.size()-trim,f)==v.size()-trim);
    rewind(f);return f;
}
int main(){
    for(unsigned channels:{1,2})for(unsigned bits:{8,16})for(unsigned rate:{8000,24000,44100,48000}){
        auto f=fixture(channels,bits,rate,1,0);
        WavePcm w;assert(w.open(f));
        int16_t block[2048];
        unsigned count=0;
        for(int n;(n=w.read(block,2048));){
            assert(n>0&&n<=2048);count+=n;
            for(int i=0;i<n;++i)assert(block[i]==(bits==16?0x3333:(0x33-128)*256));
        }
        assert(count==24000);fclose(f);
    }
    for(auto invalid:{fixture(3,16,44100,1,0),fixture(1,16,48000,3,0),fixture(1,8,8000,1,10),fixture(2,8,0,1,0)}){
        WavePcm w;assert(!w.open(invalid));fclose(invalid);
    }
    puts("PASS WAV PCM: 16 channel, rate and depth combinations, malformed/truncated files rejected");
}
