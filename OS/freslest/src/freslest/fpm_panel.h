#pragma once
#include "fpm_vm.h"

namespace fpm {
struct Panel {
    Program image;
    uint8_t *native;
    void release();
    bool read(const char *path);
    Machine vm;
    unsigned volume, installMask;
    bool trusted;
    const char *status;
    void open(bool signedStore);
    void paint(bool portable);
    bool input(bool portable);
};
extern Panel files,store;
bool packageName(const char *name);
const char *install(unsigned volume,const Program &p,const uint8_t *native=nullptr,uint64_t expected=0);
}
