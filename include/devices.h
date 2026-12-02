#ifndef MAGNUS_DEVICES_H
#define MAGNUS_DEVICES_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PCI_INVENTORY_LIMIT 256u
typedef uint32_t (*PciRead)(void *context, uint8_t bus, uint8_t slot,
                            uint8_t function, uint8_t offset);
typedef struct {
  uint8_t bus, slot, function, revision, klass, subclass, interface, header,
      irq, pin;
  uint16_t vendor, device, command, subvendor, subdevice;
  uint32_t bars[6];
} PciDevice;
typedef struct {
  PciDevice devices[PCI_INVENTORY_LIMIT];
  uint32_t count, total;
} PciInventory;
typedef enum {
  PCI_BAR_NONE,
  PCI_BAR_IO,
  PCI_BAR_MEM32,
  PCI_BAR_MEM64,
  PCI_BAR_HIGH,
  PCI_BAR_RESERVED
} PciBarKind;
typedef struct {
  PciBarKind kind;
  uint64_t address;
  uint8_t prefetch;
} PciBar;
void pci_inventory_scan(PciInventory *inventory, PciRead read, void *context);
int pci_parse_address(const char *text, uint8_t *bus, uint8_t *slot,
                      uint8_t *function);
const PciDevice *pci_inventory_find(const PciInventory *inventory, uint8_t bus,
                                    uint8_t slot, uint8_t function);
PciBar pci_decode_bar(const PciDevice *device, unsigned index);
const char *pci_class_name(const PciDevice *device);
const char *pci_driver_candidate(const PciDevice *device);
int pci_filter_matches(const PciDevice *device, const char *filter);
void devices_init(void);
void devices_command(unsigned argc, char **argv);
#ifdef __cplusplus
}
#endif
#endif
