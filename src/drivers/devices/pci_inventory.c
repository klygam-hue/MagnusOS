#include "devices.h"
#include "kernel.h"
/* Только чтение configuration space. Размеры BAR не измеряем записью
 * 0xffffffff. */
void pci_inventory_scan(PciInventory *inventory, PciRead read, void *context) {
  if (!inventory)
    return;
  memset(inventory, 0, sizeof(*inventory));
  if (!read)
    return;
  for (unsigned b = 0; b < 256; ++b)
    for (unsigned s = 0; s < 32; ++s) {
      uint32_t id = read(context, (uint8_t)b, (uint8_t)s, 0, 0);
      if (!(id & 65535) || (id & 65535) == 65535)
        continue;
      uint32_t first_header = read(context, (uint8_t)b, (uint8_t)s, 0, 12);
      unsigned functions = (first_header & 0x800000) ? 8 : 1;
      for (unsigned f = 0; f < functions; ++f) {
        id = f ? read(context, (uint8_t)b, (uint8_t)s, (uint8_t)f, 0) : id;
        if (!(id & 65535) || (id & 65535) == 65535)
          continue;
        ++inventory->total;
        if (inventory->count == PCI_INVENTORY_LIMIT)
          continue;
        PciDevice *d = &inventory->devices[inventory->count++];
        d->bus = (uint8_t)b;
        d->slot = (uint8_t)s;
        d->function = (uint8_t)f;
        d->vendor = (uint16_t)id;
        d->device = (uint16_t)(id >> 16);
        uint32_t klass = read(context, d->bus, d->slot, d->function, 8);
        d->revision = (uint8_t)klass;
        d->interface = (uint8_t)(klass >> 8);
        d->subclass = (uint8_t)(klass >> 16);
        d->klass = (uint8_t)(klass >> 24);
        d->command = (uint16_t)read(context, d->bus, d->slot, d->function, 4);
        d->header =
            (uint8_t)(read(context, d->bus, d->slot, d->function, 12) >> 16);
        uint32_t irq = read(context, d->bus, d->slot, d->function, 0x3c);
        d->irq = (uint8_t)irq;
        d->pin = (uint8_t)(irq >> 8);
        unsigned kind = d->header & 127, bars = kind == 0   ? 6
                                                : kind == 1 ? 2
                                                            : 0;
        for (unsigned i = 0; i < bars; ++i)
          d->bars[i] = read(context, d->bus, d->slot, d->function,
                            (uint8_t)(16 + i * 4));
        if (kind == 0) {
          uint32_t sub = read(context, d->bus, d->slot, d->function, 0x2c);
          d->subvendor = (uint16_t)sub;
          d->subdevice = (uint16_t)(sub >> 16);
        }
      }
    }
}
static int hex(char c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                : -1;
}
int pci_parse_address(const char *text, uint8_t *bus, uint8_t *slot,
                      uint8_t *function) {
  if (!text || !bus || !slot || !function || strlen(text) != 7 ||
      text[2] != ':' || text[5] != '.')
    return 0;
  int a = hex(text[0]), b = hex(text[1]), c = hex(text[3]), d = hex(text[4]),
      f = hex(text[6]);
  if (a < 0 || b < 0 || c < 0 || d < 0 || f < 0 || c * 16 + d > 31 || f > 7)
    return 0;
  *bus = (uint8_t)(a * 16 + b);
  *slot = (uint8_t)(c * 16 + d);
  *function = (uint8_t)f;
  return 1;
}
const PciDevice *pci_inventory_find(const PciInventory *inventory, uint8_t b,
                                    uint8_t s, uint8_t f) {
  if (!inventory || inventory->count > PCI_INVENTORY_LIMIT)
    return 0;
  for (unsigned i = 0; i < inventory->count; ++i) {
    const PciDevice *d = &inventory->devices[i];
    if (d->bus == b && d->slot == s && d->function == f)
      return d;
  }
  return 0;
}
PciBar pci_decode_bar(const PciDevice *d, unsigned index) {
  PciBar result = {PCI_BAR_NONE, 0, 0};
  if (!d)
    return result;
  unsigned header = d->header & 127, count = header == 0   ? 6
                                             : header == 1 ? 2
                                                           : 0;
  if (index >= count)
    return result;
  for (unsigned i = 0; i < index; ++i) {
    uint32_t raw = d->bars[i];
    if (raw && raw != 0xffffffffu && !(raw & 1) && (raw & 6) == 4) {
      if (i + 1 == index) {
        result.kind = PCI_BAR_HIGH;
        return result;
      }
      ++i;
    }
  }
  uint32_t raw = d->bars[index];
  if (!raw || raw == 0xffffffffu)
    return result;
  if (raw & 1) {
    result.kind = PCI_BAR_IO;
    result.address = raw & ~3u;
    return result;
  }
  result.prefetch = (raw & 8) != 0;
  if ((raw & 6) == 6 || ((raw & 6) == 4 && index + 1 == count)) {
    result.kind = PCI_BAR_RESERVED;
    return result;
  }
  result.address = raw & ~15u;
  if ((raw & 6) == 4) {
    result.kind = PCI_BAR_MEM64;
    result.address |= (uint64_t)d->bars[index + 1] << 32;
  } else
    result.kind = PCI_BAR_MEM32;
  return result;
}
const char *pci_class_name(const PciDevice *d) {
  if (!d)
    return "unknown";
  switch (d->klass) {
  case 1:
    return d->subclass == 8   ? "NVMe/storage"
           : d->subclass == 6 ? "SATA/storage"
                              : "storage";
  case 2:
    return "network";
  case 3:
    return "display";
  case 4:
    return d->subclass == 3 ? "HDA/audio" : "multimedia/audio";
  case 6:
    return "bridge";
  case 7:
    return "communication";
  case 8:
    return "system";
  case 9:
    return "input";
  case 0x0c:
    return d->subclass == 3 ? "USB controller" : "serial bus";
  default:
    return "other";
  }
}
const char *pci_driver_candidate(const PciDevice *d) {
  if (!d)
    return "none";
  if (d->klass == 2 && d->vendor == 0x8086 &&
      (d->device == 0x100e || d->device == 0x100f))
    return "e1000 (I/O BAR required, unverified)";
  if (d->klass == 2 && d->vendor == 0x10ec && d->device == 0x8168)
    return "rtl8168 (experimental, I/O BAR required)";
  if (d->klass == 4 && d->subclass == 1 && d->vendor == 0x8086) {
    switch (d->device) {
    case 0x2415:
    case 0x2425:
    case 0x2445:
    case 0x2485:
    case 0x24c5:
    case 0x24d5:
    case 0x266e:
    case 0x27de:
      return "ich-ac97 (I/O BARs required, unverified)";
    default:
      break;
    }
  }
  return "none";
}
int pci_filter_matches(const PciDevice *d, const char *filter) {
  if (!d || !filter)
    return 0;
  if (!strcmp(filter, "all"))
    return 1;
  if (!strcmp(filter, "net"))
    return d->klass == 2;
  if (!strcmp(filter, "audio"))
    return d->klass == 4;
  if (!strcmp(filter, "display"))
    return d->klass == 3;
  if (!strcmp(filter, "storage"))
    return d->klass == 1;
  if (!strcmp(filter, "bridge"))
    return d->klass == 6;
  if (!strcmp(filter, "usb"))
    return d->klass == 0x0c && d->subclass == 3;
  return 0;
}
