#ifndef MAGNUS_SURFACE_H
#define MAGNUS_SURFACE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Software XRGB8888 surface. Dimensions and stride are in pixels, and capacity is in bytes.
   The caller owns the buffer and must keep it available for the lifetime of the surface. */
typedef struct { uint32_t x,y,width,height; } Damage;
typedef struct {
    uint32_t *pixels;
    uint32_t width,height,stride;
    Damage dirty;
    int changed;
} Surface;
int surface_init(Surface *s, uint32_t *pixels, size_t capacity,
                 uint32_t width, uint32_t height, uint32_t stride);
void surface_fill(Surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t rgb);
int surface_damage(Surface *s, Damage *out);
#ifdef __cplusplus
}
#endif
#endif
