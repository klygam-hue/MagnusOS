#include "kernel.h"
#include "nic.h"
/* PCI configuration mechanism #1. Два отдельных аппаратных backend:
   Intel 82540EM/82545EM и экспериментальный базовый RTL8168/8111 (не весь
   r8169). PHY firmware, MSI, power management и ревизионные quirk пока не
   реализованы. */
namespace {
NicInfo info{};
bool running, allocated;
constexpr unsigned count = 8;
void *rx_ring, *tx_ring;
uint8_t *rx_buffers[count], *tx_buffers[count];
unsigned rx_index, tx_index;
uint32_t in32(uint16_t p) {
  uint32_t v;
  __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p));
  return v;
}
void out32(uint16_t p, uint32_t v) {
  __asm__ volatile("outl %0,%1" ::"a"(v), "Nd"(p));
}
void out16(uint16_t p, uint16_t v) {
  __asm__ volatile("outw %0,%1" ::"a"(v), "Nd"(p));
}
void fence() { __asm__ volatile("mfence" ::: "memory"); }
uint32_t pci(unsigned b, unsigned s, unsigned f, unsigned off) {
  out32(0xcf8, 0x80000000u | b << 16 | s << 11 | f << 8 | (off & 252));
  return in32(0xcfc);
}
void pci_command(uint16_t value) {
  out32(0xcf8, 0x80000000u | unsigned(info.bus) << 16 |
                   unsigned(info.slot) << 11 | unsigned(info.function) << 8 |
                   4);
  out16(0xcfc, value);
}
uint32_t read(unsigned reg) {
  if (info.kind == 1) {
    out32(info.io, reg);
    return in32(info.io + 4);
  }
  return in32(uint16_t(info.io + reg));
}
void write(unsigned reg, uint32_t value) {
  if (info.kind == 1) {
    out32(info.io, reg);
    out32(info.io + 4, value);
  } else
    out32(uint16_t(info.io + reg), value);
}
struct __attribute__((packed)) IntelDesc {
  uint64_t addr;
  uint16_t length;
  uint8_t a, b, status, c;
  uint16_t special;
};
struct __attribute__((packed)) RealtekDesc {
  uint32_t flags, extra;
  uint64_t addr;
};
static_assert(sizeof(IntelDesc) == 16 && sizeof(RealtekDesc) == 16);
bool buffers() {
  if (allocated)
    return true;
  void *pages[18] = {};
  unsigned n = 0;
  for (; n < 18; ++n) {
    pages[n] = page_alloc();
    if (!pages[n])
      break;
  }
  if (n != 18) {
    for (unsigned i = 0; i < n; ++i)
      page_free(pages[i]);
    return false;
  }
  rx_ring = pages[0];
  tx_ring = pages[1];
  for (unsigned i = 0; i < count; ++i) {
    rx_buffers[i] = static_cast<uint8_t *>(pages[2 + i]);
    tx_buffers[i] = static_cast<uint8_t *>(pages[10 + i]);
  }
  allocated = true;
  return true;
}
bool valid_mac(const uint8_t mac[6]) {
  unsigned any = 0, all = 255;
  for (unsigned i = 0; i < 6; ++i) {
    any |= mac[i];
    all &= mac[i];
  }
  return any && all != 255 && !(mac[0] & 1);
}
} // namespace
extern "C" int nic_probe(NicInfo *out) {
  if (info.kind) {
    *out = info;
    return 1;
  }
  for (unsigned bus = 0; bus < 256; ++bus)
    for (unsigned slot = 0; slot < 32; ++slot) {
      if ((pci(bus, slot, 0, 0) & 65535) == 65535)
        continue;
      unsigned functions = (pci(bus, slot, 0, 12) & 0x800000) ? 8 : 1;
      for (unsigned f = 0; f < functions; ++f) {
        uint32_t id = pci(bus, slot, f, 0), klass = pci(bus, slot, f, 8);
        if ((klass >> 24) != 2)
          continue;
        uint16_t vendor = id & 65535, device = id >> 16;
        unsigned kind = 0;
        if (vendor == 0x8086 && (device == 0x100e || device == 0x100f))
          kind = 1;
        if (vendor == 0x10ec && device == 0x8168)
          kind = 2;
        if (!kind)
          continue;
        uint16_t io = 0;
        for (unsigned bar = 0; bar < 6; ++bar) {
          uint32_t value = pci(bus, slot, f, 16 + bar * 4);
          if ((value & 1) && !(value & 0xffff0000u)) {
            io = uint16_t(value & 0xfffc);
            break;
          }
          // Старшую половину 64-битного MMIO BAR нельзя принимать за I/O BAR.
          if (!(value & 1) && (value & 6) == 4)
            ++bar;
        }
        if (io < 0x100 || io > 0xff00)
          continue;
        info = {vendor,         device,        io,
                uint8_t(bus),   uint8_t(slot), uint8_t(f),
                uint8_t(klass), uint8_t(kind)};
        *out = info;
        return 1;
      }
    }
  *out = {};
  return 0;
}
extern "C" int nic_start(int experimental, uint8_t mac[6]) {
  if (!info.kind || (info.kind == 2 && !experimental))
    return 0;
  if (running)
    return 0;
  if (!buffers())
    return 0;
  uint16_t command = uint16_t(pci(info.bus, info.slot, info.function, 4));
  pci_command(uint16_t((command | 1 | 0x400) &
                       ~4)); // I/O разрешён, IRQ и DMA пока выключены.
  if (info.kind == 1) {
    write(0xd8, 0xffffffff);
    write(0, read(0) | (1u << 26));
    unsigned n = 0;
    for (; n < 1000000; ++n)
      if (!(read(0) & (1u << 26)))
        break;
    if (n == 1000000)
      return 0;
    write(0xd8, 0xffffffff);
    (void)read(0xc0);
    uint32_t low = read(0x5400), high = read(0x5404);
    for (unsigned i = 0; i < 4; ++i)
      mac[i] = uint8_t(low >> (i * 8));
    mac[4] = uint8_t(high);
    mac[5] = uint8_t(high >> 8);
    if (!valid_mac(mac))
      return 0;
    auto *rx = static_cast<volatile IntelDesc *>(rx_ring);
    auto *tx = static_cast<volatile IntelDesc *>(tx_ring);
    for (unsigned i = 0; i < count; ++i) {
      rx[i].addr = reinterpret_cast<uintptr_t>(rx_buffers[i]);
      rx[i].status = 0;
      tx[i].addr = reinterpret_cast<uintptr_t>(tx_buffers[i]);
      tx[i].status = 1;
    }
    write(0x2800, uint32_t(reinterpret_cast<uintptr_t>(rx_ring)));
    write(0x2804, 0);
    write(0x2808, count * 16);
    write(0x2810, 0);
    write(0x2818, count - 1);
    write(0x3800, uint32_t(reinterpret_cast<uintptr_t>(tx_ring)));
    write(0x3804, 0);
    write(0x3808, count * 16);
    write(0x3810, 0);
    write(0x3818, 0);
    write(0x410, 0x0060200a);
    write(0, read(0) | (1u << 6));
    fence();
    pci_command(uint16_t(command | 1 | 4 | 0x400));
    write(
        0x100,
        (1u << 1) | (1u << 15) |
            (1u << 26)); // RX enable, broadcast, strip FCS, 2048-byte buffers.
    write(0x400, (1u << 1) | (1u << 3) | (15u << 4) | (64u << 12));
  } else {
    outb(info.io + 0x37, 0x10);
    unsigned n = 0;
    for (; n < 1000000; ++n)
      if (!(inb(info.io + 0x37) & 0x10))
        break;
    if (n == 1000000)
      return 0;
    for (unsigned i = 0; i < 6; ++i)
      mac[i] = inb(uint16_t(info.io + i));
    if (!valid_mac(mac))
      return 0;
    out16(info.io + 0x3c, 0);
    out16(info.io + 0x3e, 0xffff);
    outb(info.io + 0x50, 0xc0);
    auto *rx = static_cast<volatile RealtekDesc *>(rx_ring);
    auto *tx = static_cast<volatile RealtekDesc *>(tx_ring);
    for (unsigned i = 0; i < count; ++i) {
      rx[i].addr = reinterpret_cast<uintptr_t>(rx_buffers[i]);
      rx[i].extra = 0;
      rx[i].flags = 0x80000000u | (i == count - 1 ? 0x40000000u : 0) | 2048;
      tx[i].addr = reinterpret_cast<uintptr_t>(tx_buffers[i]);
      tx[i].extra = 0;
      tx[i].flags = i == count - 1 ? 0x40000000u : 0;
    }
    out16(info.io + 0xe0, 0);
    out16(info.io + 0xda, 2048);
    write(0xe4, uint32_t(reinterpret_cast<uintptr_t>(rx_ring)));
    write(0xe8, 0);
    write(0x20, uint32_t(reinterpret_cast<uintptr_t>(tx_ring)));
    write(0x24, 0);
    fence();
    pci_command(uint16_t(command | 1 | 4 | 0x400));
    outb(info.io + 0x37, 0x0c);
    write(0x40, 0x03000700);
    write(0x44, 0x0000e70a);
    outb(info.io + 0xec, 0x3f);
    outb(info.io + 0x50, 0);
  }
  rx_index = tx_index = 0;
  running = true;
  return 1;
}
extern "C" void nic_stop() {
  if (!running)
    return;
  if (info.kind == 1) {
    write(0x100, 0);
    write(0x400, 0);
    write(0xd8, 0xffffffff);
  } else {
    outb(info.io + 0x37, 0);
    out16(info.io + 0x3c, 0);
  }
  uint16_t command = uint16_t(pci(info.bus, info.slot, info.function, 4));
  pci_command(uint16_t((command | 0x400) & ~4));
  running = false;
  /* DMA-страницы сохраняем зарезервированными до перезапуска: исключаем
   * use-after-free. */
}
extern "C" int nic_link() {
  return running &&
         (info.kind == 1 ? (read(8) & 2) : (inb(info.io + 0x6c) & 2));
}
extern "C" int nic_send(void *, const uint8_t *p, size_t n) {
  if (!running || !p || n < 14 || n > 1514)
    return 0;
  unsigned i = tx_index;
  if (info.kind == 1) {
    auto *ring = static_cast<volatile IntelDesc *>(tx_ring);
    if (!(ring[i].status & 1))
      return 0;
    memcpy(tx_buffers[i], p, n);
    ring[i].length = uint16_t(n);
    ring[i].a = 0;
    ring[i].b = 0x0b;
    ring[i].status = 0;
    fence();
    tx_index = (i + 1) % count;
    write(0x3818, tx_index);
  } else {
    auto *ring = static_cast<volatile RealtekDesc *>(tx_ring);
    if (ring[i].flags & 0x80000000u)
      return 0;
    memcpy(tx_buffers[i], p, n);
    ring[i].extra = 0;
    fence();
    ring[i].flags =
        0xb0000000u | (i == count - 1 ? 0x40000000u : 0) | uint32_t(n);
    fence();
    tx_index = (i + 1) % count;
    outb(info.io + 0x38, 0x40);
  }
  return 1;
}
extern "C" void nic_poll(void (*receive)(const uint8_t *, size_t)) {
  if (!running)
    return;
  for (unsigned batch = 0; batch < count; ++batch) {
    unsigned i = rx_index;
    size_t n = 0;
    bool valid = false;
    if (info.kind == 1) {
      auto *ring = static_cast<volatile IntelDesc *>(rx_ring);
      uint8_t status = ring[i].status;
      if (!(status & 1))
        break;
      fence();
      n = ring[i].length;
      valid = (status & 2) && !ring[i].c && n >= 14 && n <= 1514;
      if (valid)
        receive(rx_buffers[i], n);
      ring[i].status = 0;
      fence();
      write(0x2818, i);
    } else {
      auto *ring = static_cast<volatile RealtekDesc *>(rx_ring);
      uint32_t flags = ring[i].flags;
      if (flags & 0x80000000u)
        break;
      fence();
      n = flags & 0x3fff;
      valid = (flags & 0x30000000u) == 0x30000000u && !(flags & 0x00780000u) &&
              n >= 18 && n <= 1518;
      if (valid)
        receive(rx_buffers[i], n - 4);
      ring[i].extra = 0;
      fence();
      ring[i].flags = 0x80000000u | (i == count - 1 ? 0x40000000u : 0) | 2048;
    }
    rx_index = (i + 1) % count;
  }
}
