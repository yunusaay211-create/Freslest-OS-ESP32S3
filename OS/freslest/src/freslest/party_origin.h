#pragma once
#include <cstring>

namespace party {
// USB-only links have no network endpoint. HTTPS links must fit the device
// confirmation view and contain only a host and optional port.
inline bool validStoreOrigin(const char *s) {
    if(!s)return false;
    if(!strcmp(s,"USB"))return true;
    if(strlen(s)>119 || strncmp(s,"https://",8))return false;
    const char *label=s+8;
    for(s=label;;++s){
        if(!*s || *s==':' || *s=='.'){
            if(s==label || s-label>63 || s[-1]=='-')return false;
            if(*s!='.')break;
            label=s+1;
        }else if(!(*s>='a' && *s<='z') && !(*s>='0' && *s<='9') && !(*s=='-' && s!=label))return false;
    }
    if(!*s)return true;
    unsigned port=0;
    for(++s;*s;++s){
        if(*s<'0' || *s>'9')return false;
        port=port*10+unsigned(*s-'0');
        if(port>65535)return false;
    }
    return port>0;
}
}
