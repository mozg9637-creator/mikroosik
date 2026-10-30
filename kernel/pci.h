#ifndef PCI_H
#define PCI_H
#include <stdint.h>

typedef struct { uint8_t bus, dev, fn, cls, sub; uint16_t vendor, device; } pci_dev_t;
typedef void (*pci_cb)(const pci_dev_t* d, void* ctx);

uint32_t pci_read32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off);
void     pci_write32(uint8_t bus, uint8_t dev, uint8_t fn, uint8_t off, uint32_t v);
int      pci_enum(pci_cb cb, void* ctx);   // число найденных функций (шины 0-31)

#endif
