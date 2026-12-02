#include "kernel.h"
#include "terminal_text.h"
#include "display.h"
#include "settings.h"
namespace {
volatile uint16_t *const vga = reinterpret_cast<volatile uint16_t *>(0xb8000);
size_t x, y;
uint8_t color = 0x07;
bool serial_ok, serial_access = true;
bool batching;
TerminalDecoder decoder{};
void cursor() {
  if(*reinterpret_cast<volatile uint32_t *>(0x6000)==0x4d464230) return;
  uint16_t pos = static_cast<uint16_t>(y * 80 + x);
  outb(0x3d4, 14);
  outb(0x3d5, pos >> 8);
  outb(0x3d4, 15);
  outb(0x3d5, pos & 255);
}
void serial_raw(char c) {
  if (!serial_ok)
    return;
  /* Ограничение ожидания сохраняет работоспособность без COM-порта. */
  for (unsigned i = 0; i < 100000; ++i) {
    if (inb(0x3fd) & 0x20) {
      outb(0x3f8, static_cast<uint8_t>(c));
      return;
    }
  }
}
void serial_put(char c) { if (serial_access) serial_raw(c); }
void scroll() {
  if (y < 25)
    return;
  for (size_t i = 0; i < 24 * 80; ++i)
    vga[i] = vga[i + 80];
  for (size_t i = 24 * 80; i < 25 * 80; ++i)
    vga[i] = (uint16_t(color) << 8) | ' ';
  y = 24;
}
void codepoint(void *, uint32_t c) {
  if(fb_console_active()) {
    if(c=='\n') { serial_put('\r'); serial_put('\n'); }
    else if(c=='\b') { serial_put('\b'); serial_put(' '); serial_put('\b'); }
    else if(c=='\t' || c=='\r') serial_put(char(c));
    else if(c>=32 && c!=127) {
      uint8_t bytes[4]; unsigned n=terminal_encode(c,bytes);
      for(unsigned i=0;i<n;++i) serial_put(char(bytes[i]));
    }
    fb_console_point(c); return;
  }
  if (c == '\n') {
    serial_put('\r');
    serial_put('\n');
    x = 0;
    ++y;
  } else if (c == '\r') {
    serial_put('\r');
    x = 0;
  } else if (c == '\b') {
    if (x || y) {
      if (x)
        --x;
      else {
        --y;
        x = 79;
      }
      vga[y * 80 + x] = (uint16_t(color) << 8) | ' ';
      serial_put('\b');
      serial_put(' ');
      serial_put('\b');
    }
  } else if (c == '\t') {
    unsigned spaces = 4 - unsigned(x % 4);
    while (spaces--)
      codepoint(nullptr, ' ');
    return;
  } else if (c >= 32 && c != 127) {
    uint8_t bytes[4];
    unsigned n = terminal_encode(c, bytes);
    for (unsigned i = 0; i < n; ++i)
      serial_put(char(bytes[i]));
    vga[y * 80 + x] = (uint16_t(color) << 8) | terminal_cp866(c);
    if (++x == 80) {
      x = 0;
      ++y;
    }
  } else
    return;
  scroll();
  if (!batching)
    cursor();
}
} // namespace
extern "C" void console_init() {
  outb(0x3f9, 0);
  outb(0x3fb, 0x80);
  outb(0x3f8, 1);
  outb(0x3f9, 0);
  outb(0x3fb, 3);
  outb(0x3fa, 0xc7);
  outb(0x3fc, 0x0b);
  serial_ok = inb(0x3fd) != 0xff;
  if(*reinterpret_cast<volatile uint32_t *>(0x6000)!=0x4d464230) terminal_load_font();
  console_clear();
}
extern "C" void console_clear() {
  x = y = 0;
  decoder = {};
  if(fb_console_active()) fb_console_clear(color);
  else for (size_t i = 0; i < 80 * 25; ++i) vga[i] = (uint16_t(color) << 8) | ' ';
  if (serial_ok) {
    const char *s = "\x1b[2J\x1b[H";
    while (*s)
      serial_put(*s++);
  }
  cursor();
}
extern "C" void console_color(uint8_t value) { color = value; fb_console_color(value); }
extern "C" void console_putc(char c) {
  terminal_decode(&decoder, static_cast<uint8_t>(c), codepoint, nullptr);
}
extern "C" void console_write(const char *s) {
  /* Четыре операции с портами курсора на строку вместо каждой буквы. */
  if (!s)
    return;
  bool was_batching = batching;
  batching = true;
  terminal_flush(&decoder, codepoint, nullptr);
  while (*s)
    console_putc(*s++);
  terminal_flush(&decoder, codepoint, nullptr);
  batching = was_batching;
  if (!batching)
    cursor();
}
extern "C" void console_uint(uint64_t n, unsigned base) {
  if (base < 2 || base > 16)
    return;
  char buf[65];
  size_t used = 0;
  do {
    buf[used++] = "0123456789abcdef"[n % base];
    n /= base;
  } while (n);
  while (used)
    console_putc(buf[--used]);
}
extern "C" int serial_read() { return (serial_ok && (inb(0x3fd) & 1)) ? inb(0x3f8) : -1; }
extern "C" void serial_write_byte(uint8_t byte) { serial_raw(char(byte)); }
extern "C" void console_serial_access(int enabled) { serial_access = enabled; }
extern "C" void console_secure_clear() {
  for (const char *p = "\x1b[3J"; *p; ++p) serial_put(*p);
  console_clear();
  fb_console_clear_margins();
}
extern "C" void console_reconfigure(uint8_t previous_text,uint8_t previous_accent) {
  color=settings_text_color();
  if(fb_console_active()) { fb_console_restyle(previous_text,previous_accent); return; }
  const auto *s=settings_get();
  /* Bit 7 атрибута выбирает яркий фон, а не аппаратное мигание. */
  (void)inb(0x3da); outb(0x3c0,0x10);
  uint8_t mode=inb(0x3c1);
  outb(0x3c0,uint8_t(mode&~0x88u));
  (void)inb(0x3da); outb(0x3c0,0x14); outb(0x3c0,0);
  /* Индексы VGA связываются с новой RGB-палитрой. */
  for(unsigned i=0;i<16;++i) {
    (void)inb(0x3da); outb(0x3c0,uint8_t(i)); outb(0x3c0,uint8_t(i));
    outb(0x3c8,uint8_t(i)); outb(0x3c9,uint8_t((s->palette[i]>>18)&63));
    outb(0x3c9,uint8_t((s->palette[i]>>10)&63)); outb(0x3c9,uint8_t((s->palette[i]>>2)&63));
  }
  (void)inb(0x3da); outb(0x3c0,0x20);
  for(unsigned i=0;i<80*25;++i) {
    uint8_t attribute=uint8_t(vga[i]>>8);
    if(attribute==previous_text) attribute=color;
    else if(attribute==previous_accent) attribute=settings_accent_color();
    else attribute=(attribute&15)|(color&0xf0);
    vga[i]=(vga[i]&255)|(uint16_t(attribute)<<8);
  }
}
