#include "kernel.h"
#include "terminal_text.h"
namespace {
uint8_t read(uint16_t port, uint8_t index) {
  outb(port, index);
  return inb(port + 1);
}
void write(uint16_t port, uint8_t index, uint8_t value) {
  outb(port, index);
  outb(port + 1, value);
}
} // namespace
extern "C" void terminal_load_font() {
  /* BIOS VGA 80x25 with 16-line glyphs. Select only plane 2 while loading the font.
     Restore the previous index and access registers afterward. */
  uint8_t seq_index = inb(0x3c4), gfx_index = inb(0x3ce);
  uint8_t clock = read(0x3c4, 1), mask = read(0x3c4, 2),
          memory = read(0x3c4, 4);
  const uint8_t indices[] = {0, 1, 3, 4, 5, 6, 8};
  uint8_t saved[7];
  for (unsigned i = 0; i < 7; ++i)
    saved[i] = read(0x3ce, indices[i]);
  write(0x3c4, 1, uint8_t(clock | 0x20));
  write(0x3c4, 2, 4);
  write(0x3c4, 4, uint8_t((memory | 4) & ~8u));
  write(0x3ce, 0, 0);
  write(0x3ce, 1, 0);
  write(0x3ce, 3, 0);
  write(0x3ce, 4, 2);
  write(0x3ce, 5, uint8_t(saved[4] & ~0x1bu));
  write(0x3ce, 6, 4);
  write(0x3ce, 8, 0xff);
  terminal_patch_font(reinterpret_cast<volatile uint8_t *>(0xa0000), 8192);
  for (unsigned i = 0; i < 7; ++i)
    write(0x3ce, indices[i], saved[i]);
  write(0x3c4, 2, mask);
  write(0x3c4, 4, memory);
  write(0x3c4, 3, 0); // Use font bank 0 for both normal and bright text.
  write(0x3c4, 1, clock);
  outb(0x3ce, gfx_index);
  outb(0x3c4, seq_index);
}
