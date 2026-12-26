#pragma once
#include "system_labels.h"
#include "fmui_layout.h"
#include "fmui_atlas.h"

namespace fmui {
enum Align { Left, Center, Right };

inline uint16_t mix(uint16_t a,uint16_t b,int step,int span){
    auto channel=[&](int shift,int mask){
        int start=(a>>shift)&mask, end=(b>>shift)&mask;
        return (start+(end-start)*step/span)<<shift;
    };
    return channel(11,31)|channel(5,63)|channel(0,31);
}

// Decode one UTF-8 glyph, including the Turkish letters in installed app names.
inline int readGlyph(const char *&at){
    const unsigned char lead=static_cast<unsigned char>(*at++);
    uint32_t code=lead;
    if(lead>=128){
        if(lead<0xc2 || lead>0xf4)return '?'-32;
        int count=lead>=0xf0?3:lead>=0xe0?2:lead>=0xc0?1:0;
        code=lead & (count==3?7:count==2?15:31);
        while(count--){
            unsigned char next=static_cast<unsigned char>(*at);
            if((next&0xc0)!=0x80)return '?'-32;
            code=(code<<6)|(next&63);++at;
        }
        if((lead>=0xe0 && code<0x800) || (lead>=0xf0 && code<0x10000))return '?'-32;
    }
    if(code>=32 && code<=126)return int(code)-32;
    for(unsigned i=0;i<sizeof(extraChars)/sizeof(extraChars[0]);++i)
        if(code==extraChars[i])return 95+i;
    return '?'-32;
}
extern uint8_t masks[MaskBytes];
bool prepareAtlas();

inline int textWidth(const char *s){
    int w=0;
    while(*s)w+=metrics[readGlyph(s)]>>12;
    return w;
}
inline int coverage(const uint8_t *mask, int index){
    return (mask[index>>1] >> ((index&1)?0:4)) & 7;
}
inline void palette(uint16_t (&colors)[8],uint16_t bg,uint16_t fg){
    for(int i=0;i<8;++i)colors[i]=mix(bg,fg,i,7);
}
template<class Surface>
void stamp(Surface &surface,int x,int y,int w,int h,const uint8_t *mask,const uint16_t *colors){
    for(int row=0;row<h;++row){
        int start=0,prev=0;
        for(int col=0;col<=w;++col){
            int alpha=col==w?0:coverage(mask,row*w+col);
            if(alpha==prev)continue;
            if(prev)surface.fillRect(x+start,y+row,col-start,1,colors[prev]);
            start=col;prev=alpha;
        }
    }
}
template<class Surface>
void wordmark(Surface &surface,Rect r,Wordmark word,uint16_t fg,uint16_t bg,Align align=Left){
    if(r.w<word.width || r.h<word.height)return;
    int x=r.x+(align==Center?(r.w-word.width)/2:0);
    uint16_t colors[8];palette(colors,bg,fg);
    stamp(surface,x,r.y+(r.h-word.height)/2,word.width,word.height,masks+word.offset,colors);
}
// The same glyph advances measure and paint each disjoint label rectangle.
template<class Surface>
void text(Surface &surface,Rect r,const char *s,uint16_t fg,uint16_t bg,Align align=Left){
    if(!s || !*s || r.h<FaceHeight || r.w<=0)return;
    int width=textWidth(s);
    const int ell=95+sizeof(extraChars)/sizeof(extraChars[0])-1;
    bool overflow=width>r.w;
    const char *end=s;
    if(overflow){
        width=metrics[ell]>>12;
        if(width>r.w)return;
        while(*end){
            const char *next=end;int step=metrics[readGlyph(next)]>>12;
            if(width+step>r.w)break;
            width+=step;end=next;
        }
    }
    int x=r.x+(align==Center?(r.w-width)/2:align==Right?r.w-width:0);
    int y=r.y+(r.h-FaceHeight)/2;
    uint16_t colors[8];palette(colors,bg,fg);
    while(*s){
        bool last=overflow && s==end;
        int idx=last?ell:readGlyph(s), advance=metrics[idx]>>12;
        stamp(surface,x,y,advance,FaceHeight,masks+FaceOffset+(metrics[idx]&4095)*(FaceHeight/2),colors);
        x+=advance;
        if(last)break;
    }
}
}
