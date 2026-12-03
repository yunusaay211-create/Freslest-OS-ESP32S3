#pragma once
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
        int count=lead>=0xf0?3:lead>=0xe0?2:lead>=0xc0?1:0;
        code=lead & (count==3?7:count==2?15:31);
        while(count--){
            unsigned char next=static_cast<unsigned char>(*at);
            if((next&0xc0)!=0x80)return '?'-32;
            code=(code<<6)|(next&63);++at;
        }
    }
    if(code>=32 && code<=126)return int(code)-32;
    for(unsigned i=0;i<sizeof(extraChars)/sizeof(extraChars[0]);++i)
        if(code==extraChars[i])return 95+i;
    return '?'-32;
}
inline int textWidth(const char *s,int scale=1){
    int w=0;
    while(*s)w+=(metrics[readGlyph(s)]>>12)*scale;
    return w;
}
template<class Surface>
void stamp(Surface &surface,int x,int y,int w,int h,const uint8_t *mask,const uint16_t *colors,int scale){
    for(int row=0;row<h;++row){
        int start=0,prev=0;
        for(int col=0;col<=w;++col){
            int index=row*w+col;
            int alpha=col==w?0:(mask[index/4]>>(6-(index%4)*2))&3;
            if(alpha==prev)continue;
            if(prev)surface.fillRect(x+start*scale,y+row*scale,(col-start)*scale,scale,colors[prev]);
            start=col;prev=alpha;
        }
    }
}
// Text is measured with the very same advances used to paint it. The final
// glyph is a real ellipsis and each caller supplies a disjoint pixel rectangle.
template<class Surface>
void text(Surface &surface,Rect r,const char *s,uint16_t fg,uint16_t bg,Align align=Left,int scale=1){
    if(!s || !*s || r.h<FaceHeight*scale || r.w<=0)return;
    int width=textWidth(s,scale);
    const int ell=95+sizeof(extraChars)/sizeof(extraChars[0])-1;
    bool overflow=width>r.w;
    const char *end=s;
    if(overflow){
        width=(metrics[ell]>>12)*scale;
        if(width>r.w)return;
        while(*end){
            const char *next=end;int step=(metrics[readGlyph(next)]>>12)*scale;
            if(width+step>r.w)break;
            width+=step;end=next;
        }
    }
    int x=r.x+(align==Center?(r.w-width)/2:align==Right?r.w-width:0);
    int y=r.y+(r.h-FaceHeight*scale)/2;
    const uint16_t colors[]={bg,mix(bg,fg,1,3),mix(bg,fg,2,3),fg};
    while(*s){
        bool last=overflow && s==end;
        int idx=last?ell:readGlyph(s), advance=metrics[idx]>>12;
        stamp(surface,x,y,advance,FaceHeight,face+(metrics[idx]&4095),colors,scale);
        x+=advance*scale;
        if(last)break;
    }
}
}
