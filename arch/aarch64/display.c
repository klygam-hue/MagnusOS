#include "display.h"
#include "arm64_boot.h"
#include "kernel.h"
static uint64_t revision;
uint64_t display_revision(void) { return revision; }
void display_init(void) {}
int display_info(DisplayInfo *out) {
    if (!out || !arm_fb_validate(&arm_boot.fb)) {
        return 0;
    }
    *out = (DisplayInfo){arm_boot.fb.width, arm_boot.fb.height, arm_boot.fb.width * 4};
    return 1;
}
int display_write(size_t offset, const void *data, size_t bytes) {
    DisplayInfo info;
    if (!data || !display_info(&info) || offset % 4 || bytes % 4 ||
        offset > (size_t)info.stride * info.height ||
        bytes > (size_t)info.stride * info.height - offset) {
        return 0;
    }
    const uint8_t *source = data;
    FbFormat format = arm_boot.fb.format;
    unsigned bpp = format == FB_RGB565 ? 2 : 4;
    while (bytes) {
        /* Строковый вывод не требует деления для каждого пикселя. */
        size_t column = offset % info.stride;
        size_t span = info.stride - column;
        if (span > bytes) span = bytes;
        uintptr_t target = (uintptr_t)arm_boot.fb.address +
            (offset / info.stride) * arm_boot.fb.stride + column / 4 * bpp;
        for (size_t i = 0; i < span / 4; ++i) {
            uint32_t pixel;
            __builtin_memcpy(&pixel, source + i * 4, 4);
            pixel = arm_fb_pixel(format, pixel);
            if (bpp == 2) ((volatile uint16_t *)target)[i] = (uint16_t)pixel;
            else ((volatile uint32_t *)target)[i] = pixel;
        }
        bytes -= span;
        offset += span;
        source += span;
    }
    ++revision;
    return 1;
}
