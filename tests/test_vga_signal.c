// SPDX-License-Identifier: MIT
// Digital RGB332 bus contract. No monitor or resistor is simulated by this test.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vga_pixels.h"
#include "vga_tuning.h"
#include "doom_rgb332.h"

enum { W=640, H=480, N=W*H };
static uint16_t src[N], words[N];
static uint8_t frame[N], region[N], indices[320*240], rgb[768];
static uint32_t palette[256];

static unsigned bus(unsigned r,unsigned g,unsigned b) {
    return (r/32)*32+(g/32)*4+b/64;
}
static uint16_t pixel(unsigned r,unsigned g,unsigned b) {
    return (uint16_t)((r/8)*2048+(g/4)*32+b/8);
}
static void paint(unsigned fit) {
    assert(vga_convert_fit(frame,src,W,H,NULL,false,false,0,0,fit));
}

static unsigned check_quantizers(unsigned mode) {
    unsigned bad=0, gray=0, tinted=0, codes=0, levels=0;
    unsigned tune=VGA_DEFAULT | mode;
    vga_os_tune(tune,false,false);
    for(unsigned i=0;i<65536;i++)src[i]=(uint16_t)i;
    paint(100);
    for(unsigned i=0;i<65536;i++){
        unsigned expected=bus((i/2048)*8,((i/32)%64)*4,(i%32)*8);
        bad+=frame[i]!=expected;
    }
    memcpy(region,frame,65536);
    for(unsigned i=0;i<65536;i++)src[i]=__builtin_bswap16(i);
    assert(vga_convert_fit(frame,src,W,H,NULL,true,false,0,0,100));
    assert(!memcmp(region,frame,65536));
    for(unsigned i=0;i<256;i++){
        unsigned c=region[pixel(i,i,i)];
        gray+=c!=bus(i,i,i);
        tinted+=c/32!=(c/4)%8;
        assert(vga_pack_rgb332(i,i,i)==bus(i,i,i));
        unsigned r=i/32,g=i/4%8,b=i%4;
        uint16_t base=pixel(r*32,g*32,b*64);
        uint16_t expanded=pixel(r*255/7,g*255/7,b*255/3);
        codes+=region[base]!=i;
        assert(region[expanded]==i);
    }
    for(unsigned ch=0;ch<3;ch++){
        int prev=-1;
        unsigned count=ch==2?4:8;
        for(unsigned i=0;i<count;i++){
            unsigned v=i*256/count;
            int c=region[pixel(ch==0?v:0,ch==1?v:0,ch==2?v:0)];
            levels+=c<=prev;
            prev=c;
        }
    }
    printf("mode=%u rgb565_mismatch=%u/65536 gray_mismatch=%u/256 gray_RG_split=%u/256 "
           "code_mismatch=%u/256 collapsed_steps=%u\n",mode,bad,gray,tinted,codes,levels);
    return bad+gray+tinted+codes+levels;
}

// Count intermediate scanlines at sharp steps. The smallest solid band is two
// pixels, distinct from a one-row rule that needs partial coverage.
static unsigned check_bands(unsigned fit, int height) {
    vga_os_tune(VGA_DEFAULT,false,false);
    vga_viewport_t v=vga_viewport(fit);
    unsigned stray=0, wrong=0;
    for(int offset=0;offset<(height==2 ? 4 : 20);offset++){
        for(int y=0;y<H;y++){
            unsigned c=((y+offset)/height)&1 ? 0xf800 : 0x07e0;
            for(int x=0;x<W;x++)src[y*W+x]=(uint16_t)c;
        }
        paint(fit);
        for(int y=0;y<v.h;y++){
            int sy=((2*y+1)*H)/(2*v.h);
            unsigned expected=src[sy*W]==0xf800 ? 0xe0 : 0x1c;
            const uint8_t *row=frame+(y+v.y)*W+v.x;
            // At the image boundary a clipped one-line rule must retain coverage.
            if(sy>1 && sy<H-2){
                stray+=row[0]!=0xe0 && row[0]!=0x1c;
                wrong+=row[0]!=expected;
            }
            for(int x=1;x<v.w;x++)assert(row[x]==row[0]);
        }
        memcpy(region,frame,N);
        for(int i=0;i<N;i++)src[i]=__builtin_bswap16(src[i]);
        // Change the neighbouring row, not just the output interval itself.
        int y=80-offset;
        for(int x=11;x<489;x++)src[(y-2)*W+x]=0;
        fl_damage_t d={0};
        fl_damage_add(&d,11,y-2,478,1);
        vga_convert_regions(region,src,W,H,&d,false,0,0,fit);
        assert(vga_convert_fit(frame,src,W,H,NULL,true,false,0,0,fit));
        assert(!memcmp(region,frame,N));
    }
    printf("fit=%u mixed_rows=%u wrong_side=%u band_height=%d\n",fit,stray,wrong,height);
    return stray+wrong;
}

static unsigned check_indexed(void){
    unsigned changed=0, mismatches=0;
    for(unsigned i=0;i<256;i++){
        rgb[3*i]=rgb[3*i+1]=rgb[3*i+2]=i;
        palette[i]=i*0x010101u;
    }
    for(unsigned i=0;i<sizeof indices;i++)indices[i]=(uint8_t)i;
    doom_rgb332_palette(rgb);
    for(unsigned mode=0;mode<2;mode++){
        for(unsigned ch=0;ch<3;ch++){
            unsigned mask=ch==0?0xe0:ch==1?0x1c:3;
            for(unsigned gain=5;gain<=15;gain++){
                unsigned shift=4+4*ch;
                uint32_t t=(VGA_DEFAULT & ~(15u<<shift)) | (gain<<shift) | mode;
                vga_os_tune(t,false,false);
                doom_rgb332_tune(t,false,false);
                assert(vga_convert_fit(frame,indices,320,240,palette,false,false,0,0,100));
                assert(doom_rgb332_frame(words,indices,false,0,0,100));
                unsigned last=0;
                for(unsigned i=0;i<256;i++){
                    unsigned p=2*i,c=bus(i,i,i);
                    changed+=!!(((words[p]^c)|(frame[p]^c)) & ~mask);
                    mismatches+=frame[p]!=words[p];
                    assert((words[p]&mask)>=last);
                    last=words[p]&mask;
                    assert(words[p]==words[p+1] && words[p]==words[p+W] && words[p]==words[p+W+1]);
                }
            }
        }
    }
    printf("indexed_gain unrelated=%u os_doom_mismatch=%u\n",changed,mismatches);
    return changed+mismatches;
}

int main(void){
    unsigned errors=check_quantizers(0);
    errors+=check_quantizers(1);
    for(unsigned fit=80;fit<=100;fit+=5){
        errors+=check_bands(fit,16);
        errors+=check_bands(fit,2);
    }
    errors+=check_indexed();
    return errors!=0;
}
