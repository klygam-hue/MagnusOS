#include "display.h"
#include "kernel.h"
#include "terminal_text.h"
#include "settings.h"
static uint8_t font[8192], colors[120 * 48], glyphs[120 * 48];
static unsigned cols, rows, x, y, scale;
static uint8_t color = 7;
static DisplayInfo screen;
static void draw(unsigned cx, unsigned cy) {
    unsigned i = cy * cols + cx;
    uint32_t row[24];
    const uint32_t *palette=settings_get()->palette;
    for (unsigned yy = 0; yy < 16 * scale; ++yy) {
        uint8_t bits = font[(unsigned)glyphs[i] * 32 + yy / scale];
        for (unsigned xx = 0; xx < 8 * scale; ++xx) {
            row[xx] =
                palette[(bits & (128u >> (xx / scale))) ? (colors[i] & 15) : (colors[i] >> 4)];
        }
        display_write((cy * 16 * scale + yy) * (size_t)screen.stride + cx * 8 * scale * 4, row,
                      8 * scale * 4);
    }
}
int fb_console_active(void) { return cols && rows; }
void fb_console_color(uint8_t value) { color = value; }
void fb_console_clear(uint8_t value) {
    cols = rows = x = y = 0;
    color = value;
    if (!display_info(&screen)) {
        return;
    }
    arm_font_build(font);
    scale=settings_get()->scale;
    if(!scale) scale = screen.width >= 1600 && screen.height >= 900 ? 2 : 1;
    if(screen.width/(8*scale)<10 || screen.height/(16*scale)<2) scale=1;
    cols = screen.width / (8 * scale);
    if (cols > 120) {
        cols = 120;
    }
    rows = screen.height / (16 * scale);
    if (rows > 48) {
        rows = 48;
    }
    for (unsigned i = 0; i < cols * rows; ++i) {
        glyphs[i] = ' ';
        colors[i] = color;
    }
    for (unsigned cy = 0; cy < rows; ++cy) {
        for (unsigned cx = 0; cx < cols; ++cx) {
            draw(cx, cy);
        }
    }
}
void fb_console_clear_margins(void) {
    if (!fb_console_active()) return;
    uint32_t strip[128];
    for (unsigned i = 0; i < 128; ++i) strip[i] = settings_get()->palette[color >> 4];
    for (unsigned y = 0; y < screen.height; ++y) {
        unsigned x = y < rows * 16 * scale ? cols * 8 * scale : 0;
        while (x < screen.width) {
            unsigned span = screen.width - x < 128 ? screen.width - x : 128;
            display_write((size_t)y * screen.stride + x * 4, strip, span * 4);
            x += span;
        }
    }
}
void fb_console_restyle(uint8_t previous_text,uint8_t previous_accent) {
    if(!fb_console_active()) return;
    unsigned wanted=settings_get()->scale;
    if(!wanted) wanted=screen.width>=1600 && screen.height>=900?2:1;
    if(screen.width/(8*wanted)<10 || screen.height/(16*wanted)<2) wanted=1;
    if(wanted!=scale) { fb_console_clear(settings_text_color()); return; }
    uint8_t normal=settings_text_color(),accent=settings_accent_color();
    for(unsigned i=0;i<cols*rows;++i) {
        if(colors[i]==previous_text) colors[i]=normal;
        else if(colors[i]==previous_accent) colors[i]=accent;
        else colors[i]=(colors[i]&15)|(normal&0xf0);
    }
    color=normal;
    for(unsigned cy=0;cy<rows;++cy) for(unsigned cx=0;cx<cols;++cx) draw(cx,cy);
}
void fb_console_point(uint32_t c) {
    if (!fb_console_active()) {
        return;
    }
    if (c == '\t') {
        unsigned n = 4 - x % 4;
        while (n--) {
            fb_console_point(' ');
        }
        return;
    }
    if (c == '\b') {
        if (x || y) {
            if (x) {
                --x;
            } else {
                --y;
                x = cols - 1;
            }
            glyphs[y * cols + x] = ' ';
            colors[y * cols + x] = color;
            draw(x, y);
        }
        return;
    }
    if (c == '\n') {
        x = 0;
        ++y;
    } else if (c == '\r') {
        x = 0;
    } else if (c >= 32 && c != 127) {
        glyphs[y * cols + x] = terminal_cp866(c);
        colors[y * cols + x] = color;
        draw(x, y);
        if (++x == cols) {
            x = 0;
            ++y;
        }
    }
    if (y < rows) {
        return;
    }
    for (unsigned i = 0; i < (rows - 1) * cols; ++i) {
        glyphs[i] = glyphs[i + cols];
        colors[i] = colors[i + cols];
    }
    for (unsigned i = (rows - 1) * cols; i < rows * cols; ++i) {
        glyphs[i] = ' ';
        colors[i] = color;
    }
    y = rows - 1;
    for (unsigned cy = 0; cy < rows; ++cy) {
        for (unsigned cx = 0; cx < cols; ++cx) {
            draw(cx, cy);
        }
    }
}
