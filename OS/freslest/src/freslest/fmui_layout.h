#pragma once
#include <algorithm>

namespace fmui {
struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const { return px>=x && py>=y && px<x+w && py<y+h; }
};
struct Layout {
    int width, height;
    bool vga() const { return width==640; }
    int status() const { return vga()?28:19; }
    int task() const { return height-(vga()?34:24); }
    int columns() const { return vga()?1:width==320?3:4; }
    int rows() const { return vga()?5:3; }
    int capacity() const { return columns()*rows(); }
    Rect icon(int slot) const {
        int w=vga()?86:width/columns(), h=(task()-status()-20)/rows();
        return {slot%columns()*w,status()+slot/columns()*h,w,h};
    }
    Rect window(int order) const {
        if (!vga()) return {0,status(),width,task()-status()};
        return {92+order*10,status()+12+order*9,484,344};
    }
    Rect client(Rect r) const {
        int title=vga()?22:18, frame=vga()?2:0;
        return {r.x+frame,r.y+title,r.w-frame*2,r.h-title-frame};
    }
    int taskWidth() const { return (width-40)/4<100?(width-40)/4:100; }
};
constexpr unsigned short rgb(unsigned c) {
    return ((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&31);
}
}
