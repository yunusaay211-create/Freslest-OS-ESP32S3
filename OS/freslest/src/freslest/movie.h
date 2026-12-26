#pragma once
#include <stdint.h>
#include <string.h>
#include <strings.h>
namespace movie {
inline bool isMovie(const char *name){
 const char *dot=strrchr(name,'.');
 return dot && !strcasecmp(dot,".fsv");
}
const char *play(const char *path,bool sd,bool usb,uint32_t revision,bool *complete=nullptr);
}
