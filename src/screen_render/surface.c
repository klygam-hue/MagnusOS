#include "surface.h"
/* This API is independent of VGA and VBE. A compositor can draw in RAM and pass dirty regions to the driver.
   Access is single-threaded. Surfaces and their pointers must originate in the kernel. */
int surface_init(Surface *s, uint32_t *pixels, size_t capacity,
                 uint32_t width, uint32_t height, uint32_t stride) {
    if (!s) return 0;
    *s=(Surface){0};
    if (!pixels || (uintptr_t)pixels % _Alignof(uint32_t) || !width || !height ||
        width>8192 || height>8192 || stride<width || stride>8192 ||
        (size_t)stride > capacity/sizeof(uint32_t)/height) return 0;
    *s=(Surface){pixels,width,height,stride,{0},0};
    return 1;
}
void surface_fill(Surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t rgb) {
    if (!s || !s->pixels || !width || !height) return;
    /* Use 64-bit arithmetic to avoid overflow with out-of-bounds coordinates. */
    int64_t right=(int64_t)x+width, bottom=(int64_t)y+height;
    int64_t left=x<0?0:x, top=y<0?0:y;
    if (right>s->width) right=s->width;
    if (bottom>s->height) bottom=s->height;
    if (left>=right || top>=bottom) return;
    for (int64_t row=top; row<bottom; ++row)
        for (int64_t col=left; col<right; ++col)
            s->pixels[(size_t)row*s->stride+(size_t)col]=rgb & 0xffffff;
    if (s->changed) {
        uint32_t r=s->dirty.x+s->dirty.width, b=s->dirty.y+s->dirty.height;
        if (left>s->dirty.x) left=s->dirty.x;
        if (top>s->dirty.y) top=s->dirty.y;
        if (right<r) right=r;
        if (bottom<b) bottom=b;
    }
    s->dirty=(Damage){(uint32_t)left,(uint32_t)top,(uint32_t)(right-left),(uint32_t)(bottom-top)};
    s->changed=1;
}
int surface_damage(Surface *s, Damage *out) {
    if (!s || !out || !s->changed) return 0;
    *out=s->dirty; s->changed=0; return 1;
}
