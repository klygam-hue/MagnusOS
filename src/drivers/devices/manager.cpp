#include "i18n.h"
#include "ac97.h"
#include "audio.h"
#include "devices.h"
#include "kernel.h"
#include "net.h"
#include "nic.h"
namespace {
PciInventory inventory;
uint32_t read(void *, uint8_t bus, uint8_t slot, uint8_t function,
              uint8_t reg) {
  uint32_t address = 0x80000000u | uint32_t(bus) << 16 | uint32_t(slot) << 11 |
                     uint32_t(function) << 8 | (reg & 252);
  __asm__ volatile("outl %0,%1" ::"a"(address), "Nd"(uint16_t(0xcf8)));
  uint32_t value;
  __asm__ volatile("inl %1,%0" : "=a"(value) : "Nd"(uint16_t(0xcfc)));
  return value;
}
void line(const char *s) {
  console_message(s);
  console_putc('\n');
}
void hex(uint64_t n, unsigned digits) {
  for (unsigned i = digits; i > 0; --i)
    console_putc("0123456789abcdef"[(n >> ((i - 1) * 4)) & 15]);
}
void address(const PciDevice *d) {
  hex(d->bus, 2);
  console_putc(':');
  hex(d->slot, 2);
  console_putc('.');
  hex(d->function, 1);
}
bool filter_valid(const char *s) {
  return !strcmp(s, "all") || !strcmp(s, "net") || !strcmp(s, "audio") ||
         !strcmp(s, "display") || !strcmp(s, "storage") ||
         !strcmp(s, "bridge") || !strcmp(s, "usb");
}
bool page(const char *s, unsigned *out) {
  unsigned n = 0;
  if (!s || !*s)
    return false;
  for (unsigned i = 0; s[i]; ++i) {
    if (i >= 3 || s[i] < '0' || s[i] > '9')
      return false;
    n = n * 10 + unsigned(s[i] - '0');
  }
  if (!n)
    return false;
  *out = n;
  return true;
}
void details(const PciDevice *d) {
  address(d);
  console_message("  ");
  console_message(pci_class_name(d));
  console_putc('\n');
  console_message("Vendor/device: ");
  hex(d->vendor, 4);
  console_putc(':');
  hex(d->device, 4);
  console_message(" revision: ");
  hex(d->revision, 2);
  console_message("\nClass/subclass/interface: ");
  hex(d->klass, 2);
  console_putc('/');
  hex(d->subclass, 2);
  console_putc('/');
  hex(d->interface, 2);
  console_message("\nHeader: ");
  hex(d->header, 2);
  console_message(" command: 0x");
  hex(d->command, 4);
  console_message("\nI/O decode: ");
  console_message(d->command & 1 ? "on" : "off");
  console_message(" MMIO decode: ");
  console_message(d->command & 2 ? "on" : "off");
  console_message(" bus master: ");
  line(d->command & 4 ? "on" : "off");
  console_message("IRQ line/pin (firmware values): ");
  console_uint(d->irq, 10);
  console_putc('/');
  console_uint(d->pin, 10);
  console_putc('\n');
  console_message("Driver candidate: ");
  line(pci_driver_candidate(d));
  for (unsigned i = 0; i < 6; ++i) {
    PciBar bar = pci_decode_bar(d, i);
    if (bar.kind == PCI_BAR_NONE || bar.kind == PCI_BAR_HIGH)
      continue;
    console_message("BAR");
    console_uint(i, 10);
    console_message(": ");
    console_message(bar.kind == PCI_BAR_IO      ? "I/O"
                  : bar.kind == PCI_BAR_MEM64 ? "MMIO64"
                  : bar.kind == PCI_BAR_MEM32 ? "MMIO32"
                                              : "reserved/invalid");
    console_message(" 0x");
    console_uint(bar.address, 16);
    if (bar.prefetch)
      console_message(" prefetchable");
    console_putc('\n');
  }
  line("BAR sizes not probed. Candidate does not mean attached or working.");
  line("Use devices drivers for live subsystem state; devices refresh updates "
       "PCI snapshot.");
}
} // namespace
extern "C" void devices_init() {
  pci_inventory_scan(&inventory, read, nullptr);
}
extern "C" void devices_command(unsigned argc, char **argv) {
  if (!argc || !argv)
    return;
  const char *op = argc > 1 ? argv[1] : "list";
  if (!strcmp(op, "refresh") && argc == 2) {
    devices_init();
    line("PCI inventory refreshed; drivers and settings unchanged");
    return;
  }
  if (!strcmp(op, "show")) {
    uint8_t b, s, f;
    if (argc != 3 || !pci_parse_address(argv[2], &b, &s, &f)) {
      line("usage: devices show <bb:ss.f> (hex)");
      return;
    }
    const PciDevice *d = pci_inventory_find(&inventory, b, s, f);
    if (d)
      details(d);
    else
      line("error: PCI address not present in stored inventory");
    return;
  }
  if (!strcmp(op, "drivers") && argc == 2) {
    char net[] = "net", audio[] = "audio", status[] = "status";
    char *network_args[] = {net, status};
    char *audio_args[] = {audio, status};
    network_command(2, network_args);
    audio_command(2, audio_args);
    line("Other PCI devices: no attached driver reported by this manager");
    return;
  }
  if (!strcmp(op, "net") && argc >= 2) {
    network_command(argc - 1, argv + 1);
    return;
  }
  if (!strcmp(op, "router") && argc >= 2) {
    router_command(argc - 1, argv + 1);
    return;
  }
  if (!strcmp(op, "list")) {
    if (argc > 4) {
      line("usage: devices list [all|net|audio|display|storage|usb|bridge] "
           "[page]");
      return;
    }
    const char *filter = argc > 2 ? argv[2] : "all";
    unsigned selected = 1;
    if (!filter_valid(filter) || (argc == 4 && !page(argv[3], &selected))) {
      line("error: invalid device filter or page (starts at 1)");
      return;
    }
    unsigned matching = 0;
    for (unsigned i = 0; i < inventory.count; ++i)
      matching += pci_filter_matches(&inventory.devices[i], filter);
    unsigned pages = (matching + 11) / 12;
    if (!pages)
      pages = 1;
    if (selected > pages) {
      line("error: page out of range");
      return;
    }
    console_message("PCI devices, filter ");
    console_write(filter);
    console_message(" page ");
    console_uint(selected, 10);
    console_putc('/');
    console_uint(pages, 10);
    console_putc('\n');
    unsigned row = 0;
    for (unsigned i = 0; i < inventory.count; ++i) {
      const PciDevice *d = &inventory.devices[i];
      if (!pci_filter_matches(d, filter))
        continue;
      unsigned n = row++;
      if (n < (selected - 1) * 12 || n >= selected * 12)
        continue;
      address(d);
      console_message(" ");
      hex(d->vendor, 4);
      console_putc(':');
      hex(d->device, 4);
      console_message(" ");
      line(pci_class_name(d));
    }
    console_message("Stored/total: ");
    console_uint(inventory.count, 10);
    console_putc('/');
    console_uint(inventory.total, 10);
    console_putc('\n');
    if (inventory.total > inventory.count)
      line("Inventory truncated at 256 devices");
    line("Details: devices show bb:ss.f | live state: devices drivers");
    return;
  }
  line("devices list [filter] [page] | show bb:ss.f | refresh | drivers | net "
       "<command> | router <command>");
  line("Audio controls: audio help. No arbitrary PCI register writes or driver "
       "downloads.");
}
