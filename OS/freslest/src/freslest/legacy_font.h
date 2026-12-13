#pragma once
#include <LovyanGFX.hpp>

// Preserve Font0's 6x8 cell and ASCII. The extra columns below are addressed
// by decoded Unicode, never by CP437 or by individual bytes of a UTF-8 string.
namespace {
class SystemFont final : public lgfx::GLCDfont {
    static constexpr uint16_t codes[] = {u'Ç',u'ç',u'Ğ',u'ğ',u'İ',u'ı',u'Ö',u'ö',u'Ş',u'ş',u'Ü',u'ü'};
    static constexpr uint8_t cells[][5] = {
        {0x1e,0x21,0xa1,0x61,0x12},{0x18,0x24,0xa4,0x64,0x24},
        {0x38,0x45,0x46,0x55,0x34},{0x18,0xa5,0xa6,0xa5,0x7c},
        {0,0x44,0x7d,0x44,0},{0,0x44,0x7c,0x40,0},
        {0x38,0x45,0x44,0x45,0x38},{0x30,0x49,0x48,0x49,0x30},
        {0x22,0x25,0xa5,0x65,0x19},{0x20,0x2c,0xb4,0x74,0x04},
        {0x3c,0x41,0x40,0x41,0x3c},{0x38,0x41,0x40,0x21,0x78}
    };
    static constexpr uint8_t info[]={0,11,5};
    static int indexOf(uint16_t code){
        for(unsigned i=0;i<sizeof(codes)/sizeof(*codes);++i)if(codes[i]==code)return i;
        return -1;
    }
public:
    constexpr SystemFont():GLCDfont(cells,info,6,8,7){}
    bool updateFontMetric(lgfx::FontMetrics *m,uint16_t c) const override{
        return indexOf(c)>=0 || lgfx::fonts::Font0.updateFontMetric(m,c);
    }
    size_t drawChar(lgfx::LGFXBase *gfx,int32_t x,int32_t y,uint16_t c,const lgfx::TextStyle *style,
                    lgfx::FontMetrics *m,int32_t &filled) const override{
        int idx=indexOf(c);
        if(idx<0)return lgfx::fonts::Font0.drawChar(gfx,x,y,c,style,m,filled);
        return GLCDfont::drawChar(gfx,x,y,idx,style,m,filled);
    }
};
constexpr SystemFont systemFont{};
}
