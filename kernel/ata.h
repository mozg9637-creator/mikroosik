#ifndef ATA_H
#define ATA_H
#include <stdint.h>
typedef struct {
    int present;
    char model[41];
    uint32_t sectors;
} ata_drive_info_t;
void ata_identify(int drive_index, ata_drive_info_t* out);

// Реальное чтение/запись одного 512-байтового сектора через PIO LBA28 на
// primary ATA канале (0x1F0). drive: 0 = master, 1 = slave - тот же канал,
// оба реальных физических (или эмулированных) диска, переключение через
// drive-select бит. Возвращают 1 при успехе, 0 при ошибке/таймауте/если
// диска с этим индексом нет. ata_write_sector действительно пишет байты на
// диск - используется и файловой системой MiniOS (kernel/fs.c, всегда диск 0),
// и реальным инсталлятором (gui/installer.c, выбранный пользователем диск).
int ata_read_sector(int drive, uint32_t lba, uint8_t* buf512);
int ata_write_sector(int drive, uint32_t lba, const uint8_t* buf512);

#endif
