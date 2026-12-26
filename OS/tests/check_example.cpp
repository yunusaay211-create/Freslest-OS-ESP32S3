#include "avi_mjpeg.h"
#include <cassert>
#include <vector>

int main(int argc, char **argv){
    assert(argc==2);
    mjpeg::Reader reader{};
    auto *file=fopen(argv[1],"rb");
    assert(file && reader.open(file));
    assert(reader.width==192 && reader.height==128 && reader.frames==60);
    assert(reader.due(1000000)==15);
    mjpeg::Image image{};
    image.fit(192,128,320,136);
    std::vector<uint8_t> jpeg(mjpeg::MaxFrame);
    std::vector<uint16_t> output(image.w*image.h);
    image.pixels=output.data();
    uint32_t size=0;
    for(unsigned i=0;i<60;++i){
        assert(reader.next(jpeg.data(),size));
        assert(image.decode(jpeg.data(),size));
    }
    assert(!reader.next(jpeg.data(),size));
    assert(!fclose(file));
    puts("PASS example AVI 192x128 15 Hz all 60 frames decoded with firmware reader");
}
