#pragma once
#include "fpm_vm.h"
namespace fpm {struct Panel;}
namespace fpm2 {
bool readLocal(fpm::Program&, const char*,uint8_t **retain=nullptr);
bool valid(const uint8_t*,size_t);
bool start(fpm::Panel*);
bool active();
void tick();
}
