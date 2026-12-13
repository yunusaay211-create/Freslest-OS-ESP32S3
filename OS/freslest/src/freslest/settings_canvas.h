#pragma once
#include "ui_canvas.h"

// Settings share the app canvas so the same rounding drives input and paint.
static inline bool settingCompact(){return uiCanvasCompact();}
static inline fmui::Rect settingBox(int x,int y,int w,int h){return uiBox(x,y,w,h);}
static inline bool settingHit(int x,int y,int w,int h){return uiCanvasHit(x,y,w,h);}
static inline int settingPointerX(){return uiCanvasPointerX();}
static inline int settingPointerY(){return uiCanvasPointerY();}
static inline void settingHint(int y,const char *s){
    fmui::mono(settingBox(20,y,440,16),s,TH().dim,TH().bg);
}
