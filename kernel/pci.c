#include "pci.h"
#include "io.h"

static uint32_t addr(uint8_t b, uint8_t d, uint8_t f, uint8_t off) {
    return 0x80000000u | ((uint32_t)b << 16) | ((uint32_t)d << 11) | ((uint32_t)f << 8) | (off & 0xFC);
}
uint32_t pci_read32(uint8_t b, uint8_t d, uint8_t f, uint8_t off) { outl(0xCF8, addr(b, d, f, off)); return inl(0xCFC); }
void pci_write32(uint8_t b, uint8_t d, uint8_t f, uint8_t off, uint32_t v) { outl(0xCF8, addr(b, d, f, off)); outl(0xCFC, v); }

int pci_enum(pci_cb cb, void* ctx) {
    int n = 0;
    for (int b = 0; b < 32; b++)
        for (int d = 0; d < 32; d++) {
            uint32_t id = pci_read32((uint8_t)b, (uint8_t)d, 0, 0);
            if ((id & 0xFFFF) == 0xFFFF) continue;
            uint8_t hdr = (uint8_t)(pci_read32((uint8_t)b, (uint8_t)d, 0, 0x0C) >> 16);
            int fns = (hdr & 0x80) ? 8 : 1;
            for (int f = 0; f < fns; f++) {
                id = pci_read32((uint8_t)b, (uint8_t)d, (uint8_t)f, 0);
                if ((id & 0xFFFF) == 0xFFFF) continue;
                uint32_t cl = pci_read32((uint8_t)b, (uint8_t)d, (uint8_t)f, 8);
                pci_dev_t x = { (uint8_t)b, (uint8_t)d, (uint8_t)f, (uint8_t)(cl >> 24), (uint8_t)(cl >> 16),
                                (uint16_t)(id & 0xFFFF), (uint16_t)(id >> 16) };
                cb(&x, ctx); n++;
            }
        }
    return n;
}
