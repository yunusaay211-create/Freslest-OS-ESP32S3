#pragma once
#include <cstddef>

// Only pass system UI labels to this lookup. File names, SSIDs, app names
// supplied by packages and terminal input must retain their original bytes.
#if defined(ESP_PLATFORM) || defined(FRESLEST_LOCALE_TEST)
const char *uiLabel(const char *english);
#else
inline const char *uiLabel(const char *english){return english;}
#endif

// Return the byte boundary after at most 'columns' complete UTF-8 glyphs.
// The legacy font has a fixed advance, independent of encoded byte length.
inline size_t uiPrefix(const char *s,size_t columns,size_t maxBytes=~size_t(0)){
    size_t n=0;
    while(s[n] && columns--){
        size_t end=n+1;
        while((static_cast<unsigned char>(s[end])&0xc0)==0x80)++end;
        if(end>maxBytes)break;
        n=end;
    }
    return n;
}
