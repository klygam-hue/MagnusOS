#include "graphics.h"
int graphics_available(GraphicsBackend backend) {
  return backend == GFX_SOFTWARE;
}
int graphics_create_surface(GraphicsBackend backend, Surface *s, uint32_t *p,
                            size_t bytes, uint32_t w, uint32_t h,
                            uint32_t stride) {
  if (!s)
    return 0;
  *s = (Surface){0};
  if (!graphics_available(backend))
    return 0;
  return surface_init(s, p, bytes, w, h, stride);
}
