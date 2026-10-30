#include "ata.h"
#include "io.h"

#define ATA_PRIMARY_IO   0x1F0

static void ata_swap_string(char* dst, const uint16_t* words, int word_count) {
    for (int i = 0; i < word_count; i++) {
        dst[i * 2]     = (words[i] >> 8) & 0xFF;
        dst[i * 2 + 1] = words[i] & 0xFF;
    }
    dst[word_count * 2] = 0;
    for (int i = word_count * 2 - 1; i >= 0 && dst[i] == ' '; i--) dst[i] = 0;
}

void ata_identify(int drive_index, ata_drive_info_t* out) {
    out->present = 0;
    out->model[0] = 0;
    out->sectors = 0;

    uint8_t drive_select = drive_index == 0 ? 0xA0 : 0xB0;

    outb(ATA_PRIMARY_IO + 6, drive_select);
    outb(ATA_PRIMARY_IO + 2, 0);
    outb(ATA_PRIMARY_IO + 3, 0);
    outb(ATA_PRIMARY_IO + 4, 0);
    outb(ATA_PRIMARY_IO + 5, 0);
    outb(ATA_PRIMARY_IO + 7, 0xEC);

    uint8_t status = inb(ATA_PRIMARY_IO + 7);
    if (status == 0) return;

    uint32_t timeout = 100000;
    while ((inb(ATA_PRIMARY_IO + 7) & 0x80) && timeout--) ;
    if (timeout == 0) return;

    status = inb(ATA_PRIMARY_IO + 7);
    if (status & 0x01) return;

    timeout = 100000;
    while (!(inb(ATA_PRIMARY_IO + 7) & 0x08) && timeout--) ;
    if (timeout == 0) return;

    uint16_t id_data[256];
    for (int i = 0; i < 256; i++) {
        id_data[i] = inw(ATA_PRIMARY_IO);
    }

    out->present = 1;
    ata_swap_string(out->model, &id_data[27], 20);
    out->sectors = ((uint32_t)id_data[61] << 16) | id_data[60];
}

static int ata_wait_ready(void) {
    uint32_t timeout = 1000000;
    uint8_t status;
    do {
        status = inb(ATA_PRIMARY_IO + 7);
    } while ((status & 0x80) && --timeout); // BSY
    if (timeout == 0) return 0;
    if (status & 0x01) return 0; // ERR
    return 1;
}

static int ata_wait_drq(void) {
    uint32_t timeout = 1000000;
    uint8_t status;
    do {
        status = inb(ATA_PRIMARY_IO + 7);
        if (status & 0x01) return 0; // ERR
    } while (!(status & 0x08) && --timeout); // DRQ
    return timeout != 0;
}

int ata_read_sector(int drive, uint32_t lba, uint8_t* buf512) {
    uint8_t drive_sel = drive ? 0xF0 : 0xE0; // 0xE0=master, 0xF0=slave (bit4)
    outb(ATA_PRIMARY_IO + 6, drive_sel | ((lba >> 24) & 0x0F));
    outb(ATA_PRIMARY_IO + 1, 0x00);
    outb(ATA_PRIMARY_IO + 2, 1);
    outb(ATA_PRIMARY_IO + 3, (uint8_t)lba);
    outb(ATA_PRIMARY_IO + 4, (uint8_t)(lba >> 8));
    outb(ATA_PRIMARY_IO + 5, (uint8_t)(lba >> 16));
    outb(ATA_PRIMARY_IO + 7, 0x20); // READ SECTORS

    if (!ata_wait_ready()) return 0;
    if (!ata_wait_drq()) return 0;

    uint16_t* dst = (uint16_t*)buf512;
    for (int i = 0; i < 256; i++) {
        dst[i] = inw(ATA_PRIMARY_IO);
    }
    return 1;
}

int ata_write_sector(int drive, uint32_t lba, const uint8_t* buf512) {
    uint8_t drive_sel = drive ? 0xF0 : 0xE0; // 0xE0=master, 0xF0=slave (bit4)
    outb(ATA_PRIMARY_IO + 6, drive_sel | ((lba >> 24) & 0x0F));
    outb(ATA_PRIMARY_IO + 1, 0x00);
    outb(ATA_PRIMARY_IO + 2, 1);
    outb(ATA_PRIMARY_IO + 3, (uint8_t)lba);
    outb(ATA_PRIMARY_IO + 4, (uint8_t)(lba >> 8));
    outb(ATA_PRIMARY_IO + 5, (uint8_t)(lba >> 16));
    outb(ATA_PRIMARY_IO + 7, 0x30); // WRITE SECTORS

    if (!ata_wait_ready()) return 0;
    if (!ata_wait_drq()) return 0;

    const uint16_t* src = (const uint16_t*)buf512;
    for (int i = 0; i < 256; i++) {
        outw(ATA_PRIMARY_IO, src[i]);
    }

    // Flush write cache so data is durable on the emulated/real disk.
    outb(ATA_PRIMARY_IO + 7, 0xE7);
    ata_wait_ready();
    return 1;
}
