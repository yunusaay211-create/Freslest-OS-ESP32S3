// Fixed-size dirty regions in source pixel coordinates. Half-open bounds.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { int16_t left, top, right, bottom; } fl_rect_t;
enum { FL_DAMAGE_LIMIT = 12 };
typedef struct fl_damage { fl_rect_t rect[FL_DAMAGE_LIMIT]; uint8_t count; bool full; } fl_damage_t;
static inline void fl_damage_add(fl_damage_t *d, int x, int y, int w, int h) {
    if (d->full || w <= 0 || h <= 0) return;
    fl_rect_t r = {(int16_t)x,(int16_t)y,(int16_t)(x+w),(int16_t)(y+h)};
    for (unsigned i=0; i<d->count;) {
        fl_rect_t a = d->rect[i];
        if (r.left>a.right || a.left>r.right || r.top>a.bottom || a.top>r.bottom) { ++i; continue; }
        if (a.left<r.left) r.left=a.left;
        if (a.top<r.top) r.top=a.top;
        if (a.right>r.right) r.right=a.right;
        if (a.bottom>r.bottom) r.bottom=a.bottom;
        d->rect[i]=d->rect[--d->count];
        i=0;
    }
    if (d->count==FL_DAMAGE_LIMIT) d->full=true;
    else d->rect[d->count++]=r;
}
