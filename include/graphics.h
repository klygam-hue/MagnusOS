#ifndef MAGNUS_GRAPHICS_H
#define MAGNUS_GRAPHICS_H
#include "surface.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
  GFX_SOFTWARE = 0,
  GFX_VULKAN = 1,
  GFX_DIRECT3D12 = 2
} GraphicsBackend;
/* Kernel graphics API. Calls succeed only when the requested
 * backend is available. */
int graphics_available(GraphicsBackend backend);
int graphics_create_surface(GraphicsBackend backend, Surface *surface,
                            uint32_t *pixels, size_t bytes, uint32_t width,
                            uint32_t height, uint32_t stride);
void graphics_command(void);
#ifdef __cplusplus
}
#endif
#endif
