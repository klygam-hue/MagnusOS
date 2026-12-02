#ifndef MAGNUS_DISPLAY_H
#define MAGNUS_DISPLAY_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint32_t width, height, stride;
} DisplayInfo;
int display_info(DisplayInfo *out);
/* Программный XRGB8888, независимо от формата физического экрана. */
int display_write(size_t offset, const void *data, size_t bytes);
uint64_t display_revision(void);
void display_init(void);
int fb_console_active(void);
void fb_console_clear(uint8_t color);
void fb_console_clear_margins(void);
void fb_console_color(uint8_t color);
void fb_console_restyle(uint8_t previous_text,uint8_t previous_accent);
void fb_console_point(uint32_t point);
void arm_font_build(uint8_t *font);
#ifdef __cplusplus
}
#endif
#endif
