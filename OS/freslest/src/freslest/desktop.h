#pragma once
#include <stdint.h>
struct fl_damage;

namespace desktop_color {
constexpr uint16_t Panel = 0x2167, Border = 0x32cd, Ink = 0xffff, Selected = 0x32cd;
}

void desktopBegin();
void desktopLocaleChanged();
bool desktopVisible();
bool desktopHasWindow();
bool desktopCloseModal();
bool desktopOpenApp(uint8_t target);
void desktopUpdate(uint32_t now);
bool desktopCompose(const uint16_t *appPixels, bool appChanged);
const uint16_t *desktopPixels();
void desktopTerminalEnter();
void desktopTerminalLoop();

bool desktopAnimate(fl_damage *screen);
bool desktopPatch(const uint16_t *pixels, const fl_damage &client, fl_damage &screen);
int desktopWidth();
int desktopHeight();

void desktopWindowHeader(const char *title);
void desktopWindowHints(const char *left,const char *right);
int desktopContentHeight(int original);

bool desktopDrag(int &x,int &y,int &w,int &h);
