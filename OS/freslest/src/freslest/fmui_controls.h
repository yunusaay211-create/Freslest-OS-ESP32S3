#pragma once
// Shared application controls. Rectangles are in client pixels, even when
// the parent is a movable VGA window. Pass the same box to pointer hit tests.
#include "fmui_paint.h"
#include <cstring>
#include <cstdio>
#include <cstdarg>

namespace fmui {
inline Rect inset(Rect r,int margin) {
    return {r.x+margin,r.y,r.w-2*margin,r.h};
}

inline void label(Rect r,const char *s,uint16_t ink,uint16_t bg,Align align=Left) {
    if (!s || !*s || r.w<=0 || r.h<FaceHeight) return;
#ifdef FMUI_RECORD_TEXT
    FMUI_RECORD_TEXT(r,s);
#endif
    text(tft,r,s,ink,bg,align);
}

// Editors and diagnostic tables keep a stable advance. The mask atlas has
// a separate hinted face, so neither the caret nor glyphs need scaling.
inline void mono(Rect r,const char *s,uint16_t ink,uint16_t bg) {
    if (!s || !*s || r.w<6 || r.h<10) return;
    uint16_t colors[8]; palette(colors,bg,ink);
    for (int x=r.x; *s && x+6<=r.x+r.w; x+=6) {
        int index=readGlyph(s);
        stamp(tft,x,r.y+(r.h-10)/2,6,10,masks+MonoOffset+30*index,colors);
    }
}

inline void format(Rect r,uint16_t ink,uint16_t bg,const char *fmt,...) {
    char output[128];
    va_list args;
    va_start(args,fmt);
    vsnprintf(output,sizeof(output),fmt,args);
    va_end(args);
    mono(r,output,ink,bg);
}

inline void readout(Rect r,const char *s,uint16_t ink,uint16_t bg,Align align=Center) {
    int width=16*strlen(s);
    if (r.h<26 || width>r.w || strspn(s,Digits)!=strlen(s)) {
        label(r,s,ink,bg,align);
        return;
    }
    int x=r.x+(align==Center?(r.w-width)/2:align==Right?r.w-width:0);
    uint16_t colors[8]; palette(colors,bg,ink);
    while (*s) {
        int index=strchr(Digits,*s++)-Digits;
        stamp(tft,x,r.y+(r.h-26)/2,16,26,masks+DigitOffset+index*208,colors);
        x+=16;
    }
}

inline void symbol(int x,int y,Icon glyph,uint16_t ink,uint16_t bg) {
    uint16_t colors[8]; palette(colors,bg,ink);
    stamp(tft,x,y,GlyphSize,GlyphSize,masks+glyph*GlyphSize*GlyphSize/2,colors);
}

inline void panel(Rect r,uint16_t fill) {
    if (r.w>0 && r.h>0)
        tft.fillRoundRect(r.x,r.y,r.w,r.h,std::min(7,std::min(r.w,r.h)/3),fill);
}

enum class State : uint8_t { Normal, Focused, Selected, Pressed, Disabled };

inline void button(Rect r,const char *s,State state) {
    if (r.w<6 || r.h<FaceHeight) return;
    const auto &th=TH();
    bool press=state==State::Pressed, filled=press || state==State::Selected;
    uint16_t bg=filled?th.accent:state==State::Focused?th.selbg:th.panel;
    uint16_t ink=filled?th.bg:state==State::Disabled?th.dim:th.text;
    panel(r,bg);
    if (state==State::Focused || press)
        tft.fillRect(r.x+3,r.y+r.h-2,r.w-6,2,press?th.bg:th.accent);
    label(inset(r,3),s,ink,bg,Center);
}
inline void button(Rect r,const char *s,bool selected=false) {
    button(r,s,selected?State::Selected:State::Normal);
}

inline void row(Rect r,const char *s,bool selected,const char *value=nullptr,RowIcon icon=RowIcon::None,bool enabled=true) {
    if (r.h<FaceHeight || r.w<16) return;
    selected=selected&&enabled;
    uint16_t bg=selected?TH().selbg:TH().panel;
    panel(r,bg);
    if (selected) tft.fillRect(r.x+3,r.y+4,3,r.h-8,TH().accent);
    int end=value&&*value?std::min(r.w/2,textWidth(value)+6):0;
    int left=12;
    if (icon!=RowIcon::None && r.h>=FaceHeight && r.w>=44) {
        uint16_t colors[8]; palette(colors,bg,selected?TH().accent:TH().dim);
        constexpr int bytes=FaceHeight*FaceHeight/2;
        stamp(tft,r.x+left,r.y+(r.h-FaceHeight)/2,FaceHeight,FaceHeight,
              masks+RowOffset+int(icon)*bytes,colors);
        left+=FaceHeight+7;
    }
    label({r.x+left,r.y,r.w-left-10-end,r.h},s,enabled?TH().text:TH().dim,bg);
    if (end) label({r.x+r.w-end-8,r.y,end,r.h},value,TH().accent,bg,Right);
}

inline void meter(Rect r,int current,int total) {
    if (r.h<1 || r.w<1) return;
    panel(r,TH().panel);
    if (total>0 && current>0) {
        int w=int(int64_t(r.w)*std::min(current,total)/total);
        panel({r.x,r.y,std::max(1,w),r.h},TH().accent);
    }
}
}
