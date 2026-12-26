#include "avi_mjpeg.h"
#include <cassert>
#include <cstdlib>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
using namespace mjpeg;
static FILE *scratch(const std::vector<uint8_t>&data){
    FILE *f=tmpfile();assert(f);
    assert(fwrite(data.data(),1,data.size(),f)==data.size());
    return f;
}
int main(int argc,char **argv){
    assert(argc==3);
    const unsigned w=atoi(argv[1]),h=atoi(argv[2]);
    std::ifstream in("clip.avi",std::ios::binary);
    std::vector<uint8_t> good((std::istreambuf_iterator<char>(in)),{}), jpeg(MaxFrame);
    Reader r{};
    FILE *f=scratch(good);
    assert(r.open(f)&&r.width==w&&r.height==h&&r.frames==18&&r.due(1000000)==30);
    assert(r.due(33333)==0 && r.due(33334)==1);
    auto start=r.start;
    Image image{};
    for(auto bounds: {std::pair<unsigned,unsigned>{320,136},{480,196},{480,208},{480,222}}){
        assert(r.open(f));
        image.fit(w,h,bounds.first,bounds.second);
        assert(image.w<=bounds.first && image.h<=bounds.second);
        assert((image.w==bounds.first&&image.h==h*image.w/w)||(image.h==bounds.second&&image.w==w*image.h/h));
        std::vector<uint16_t> buf(image.w*image.h+2,0xa55a);
        image.pixels=buf.data()+1;
        uint32_t n=0;
        auto at=std::chrono::steady_clock::now();
        for(unsigned i=0;i<18;++i){
            assert(r.next(jpeg.data(),n));
            assert(image.decode(jpeg.data(),n));
            assert(buf.front()==0xa55a&&buf.back()==0xa55a);
            assert(*std::max_element(buf.begin()+1,buf.end()-1)>*std::min_element(buf.begin()+1,buf.end()-1));
        }
        auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-at);
        printf("PASS %ux%u @30 -> %ux%u / %ux%u 18 frames, host ASan decode+fit %ld us\n",
               w,h,image.w,image.h,bounds.first,bounds.second,long(elapsed.count()));
        assert(!image.decode(jpeg.data(),n-1));
        assert(!r.next(jpeg.data(),n));
        for(unsigned i=0;i<20;++i){
            assert(r.open(f));
            assert(r.next(nullptr,n)&&r.next(jpeg.data(),n));
            assert(image.decode(jpeg.data(),n));
        }
    }
    fclose(f);
    for(const char *id: {"RIFF","AVI ","avih","strh","movi","MJPG"}){
        auto a=good;
        auto loc=std::search(a.begin(),a.end(),id,id+4);
        assert(loc!=a.end());*loc=0;
        f=scratch(a);assert(!r.open(f));fclose(f);
    }
    for(size_t n:{size_t(0),size_t(11),size_t(64),good.size()-1}){
        auto a=good;a.resize(n);
        f=scratch(a);assert(!r.open(f));fclose(f);
    }
    auto bad=good;
    memset(bad.data()+start+4,255,4);
    f=scratch(bad);uint32_t n=0;
    assert(r.open(f)&&!r.next(jpeg.data(),n));fclose(f);
}
