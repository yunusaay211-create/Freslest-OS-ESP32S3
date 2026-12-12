#pragma once
#include "system_labels.h"
// Geometry shared with the pointer adapter. Glyphs stay at native resolution.
#include "fmui_controls.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
static inline bool uiCanvasCompact(){return tft.width()==320;}
static inline int uiCanvasX(int x){return uiCanvasCompact()?x*2/3:x;}
static inline int uiCanvasY(int y){return uiCanvasCompact()?36+(y-44)*5/7:y;}
static inline int uiCanvasPointerX(){return uiCanvasCompact()?(usbPointer.x*3+1)/2:usbPointer.x;}
static inline int uiCanvasPointerY(){return uiCanvasCompact()?44+((usbPointer.y-36)*7+6)/5:usbPointer.y;}
static inline bool uiCanvasHit(int x,int y,int w,int h){return usbInputHit(uiCanvasX(x),uiCanvasY(y),uiCanvasX(x+w)-uiCanvasX(x),uiCanvasY(y+h)-uiCanvasY(y));}
static inline fmui::Rect uiBox(int x,int y,int w,int h){
 return {uiCanvasX(x),uiCanvasY(y),uiCanvasX(x+w)-uiCanvasX(x),uiCanvasY(y+h)-uiCanvasY(y)};
}
