#include "ac97.h"
#include "kernel.h"
/* PCI I/O backend for Intel ICH AC'97. HDA, USB, and HDMI are unsupported here. */
namespace {
Ac97 controller{};
uint8_t bus, slot, function;
uint16_t nam, nabm;
bool extended_streams;
unsigned hda_count;
bool detected, allocated, opened, bus_master;
int last_error;
void *pages[5];
uint8_t read8(void *, uint16_t p) { return inb(p); }
uint16_t read16(void *, uint16_t p) {
  uint16_t n;
  __asm__ volatile("inw %1,%0" : "=a"(n) : "Nd"(p));
  return n;
}
uint32_t read32(void *, uint16_t p) {
  uint32_t n;
  __asm__ volatile("inl %1,%0" : "=a"(n) : "Nd"(p));
  return n;
}
void write8(void *, uint16_t p, uint8_t n) { outb(p, n); }
void write16(void *, uint16_t p, uint16_t n) {
  __asm__ volatile("outw %0,%1" ::"a"(n), "Nd"(p));
}
void write32(void *, uint16_t p, uint32_t n) {
  __asm__ volatile("outl %0,%1" ::"a"(n), "Nd"(p));
}
uint32_t pci(unsigned b, unsigned d, unsigned f, unsigned reg) {
  write32(nullptr, 0xcf8,
          0x80000000u | b << 16 | d << 11 | f << 8 | (reg & 252));
  return read32(nullptr, 0xcfc);
}
void command(bool dma) {
  uint16_t value = uint16_t(pci(bus, slot, function, 4));
  value = uint16_t((value | 1 | 0x400) & ~4u);
  if (dma)
    value |= 4;
  write16(nullptr, 0xcfc, value);
  bus_master = dma;
}
bool id(uint16_t device) {
  switch (device) {
  case 0x2415:
  case 0x2425:
  case 0x2445:
  case 0x2485:
  case 0x24c5:
  case 0x24d5:
  case 0x266e:
  case 0x27de:
    return true;
  default:
    return false;
  }
}
} // namespace
extern "C" void audio_hw_probe() {
  /* Leave the hardware state untouched at boot. */
  for (unsigned b = 0; b < 256; ++b)
    for (unsigned d = 0; d < 32; ++d) {
      if ((pci(b, d, 0, 0) & 65535) == 65535)
        continue;
      unsigned functions = (pci(b, d, 0, 12) & 0x800000) ? 8 : 1;
      for (unsigned f = 0; f < functions; ++f) {
        uint32_t klass = pci(b, d, f, 8);
        if ((klass >> 24) != 4)
          continue;
        if (((klass >> 16) & 255) == 3)
          ++hda_count;
        if (detected || ((klass >> 16) & 255) != 1)
          continue;
        uint32_t vendor = pci(b, d, f, 0);
        if ((vendor & 65535) != 0x8086 || !id(uint16_t(vendor >> 16)))
          continue;
        uint32_t a = pci(b, d, f, 16), m = pci(b, d, f, 20);
        if (!(a & 1) || !(m & 1) || (a & 0xffff0000u) || (m & 0xffff0000u))
          continue;
        uint16_t n = uint16_t(a & 0xfffc), bm = uint16_t(m & 0xfffc);
        if (n < 0x100 || n > 0xff00 || bm < 0x100 || bm > 0xff00)
          continue;
        bus = uint8_t(b);
        slot = uint8_t(d);
        function = uint8_t(f);
        nam = n;
        nabm = bm;
        extended_streams = (vendor >> 16) == 0x24c5 ||
                           (vendor >> 16) == 0x24d5 ||
                           (vendor >> 16) == 0x266e || (vendor >> 16) == 0x27de;
        detected = true;
      }
    }
}
extern "C" int audio_hw_present() { return detected; }
extern "C" unsigned audio_hw_hda_count() { return hda_count; }
extern "C" int audio_hw_open(AudioFill fill, void *context) {
  if (!detected)
    return 0;
  if (opened)
    return 1;
  if (!allocated) {
    unsigned n = 0;
    for (; n < 5; ++n) {
      pages[n] = page_alloc();
      if (!pages[n])
        break;
    }
    if (n != 5) {
      for (unsigned i = 0; i < n; ++i) {
        page_free(pages[i]);
        pages[i] = nullptr;
      }
      last_error = AC97_BAD_ARGUMENT;
      return 0;
    }
    allocated = true;
  }
  int16_t *buffers[4];
  uint32_t phys[4];
  for (unsigned i = 0; i < 4; ++i) {
    buffers[i] = static_cast<int16_t *>(pages[i + 1]);
    phys[i] = uint32_t(reinterpret_cast<uintptr_t>(pages[i + 1]));
  }
  const Ac97IO ops{nullptr, read8, read16, read32, write8, write16, write32};
  command(false);
  if (extended_streams) {
    write8(nullptr, nabm + 0x4b, 0);
    write8(nullptr, nabm + 0x5b, 0);
    write8(nullptr, nabm + 0x6b, 0);
  }
  if (!ac97_prepare(&controller, &ops, nam, nabm,
                    static_cast<Ac97Descriptor *>(pages[0]),
                    uint32_t(reinterpret_cast<uintptr_t>(pages[0])), buffers,
                    phys, fill, context)) {
    last_error = controller.error;
    command(false);
    return 0;
  }
  opened = true;
  last_error = 0;
  return 1;
}
extern "C" int audio_hw_start() {
  if (!opened)
    return 0;
  command(true);
  if (!ac97_start(&controller)) {
    last_error = controller.error;
    command(false);
    return 0;
  }
  last_error = 0;
  return 1;
}
extern "C" void audio_hw_poll() {
  if (!opened || !controller.running)
    return;
  ac97_poll(&controller);
  if (!controller.running) {
    last_error = controller.error;
    command(false);
  }
}
extern "C" void audio_hw_stop() {
  if (!opened)
    return;
  ac97_stop(&controller);
  command(false);
}
extern "C" void audio_hw_emergency_stop() {
  if (!opened && !bus_master)
    return;
  write8(nullptr, nabm + 0x1b, 0);
  controller.running = 0;
  command(false);
}
extern "C" int audio_hw_running() {
  return opened && controller.running && bus_master;
}
extern "C" int audio_hw_mute(int muted) {
  if (!opened)
    return 0;
  if (!ac97_mute(&controller, muted)) {
    last_error = controller.error;
    audio_hw_stop();
    return 0;
  }
  return 1;
}
extern "C" int audio_hw_error() { return last_error; }
