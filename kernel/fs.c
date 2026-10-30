#include "fs.h"
#include "ata.h"

#define FS_MAGIC 0x3153464Du // "MFS1"

typedef struct {
    char name[FS_NAME_MAX];
    uint32_t length;
    uint8_t used;
} __attribute__((packed)) fs_slot_t;

typedef struct {
    uint32_t magic;
    uint32_t file_count;
    fs_slot_t slots[FS_MAX_FILES];
} __attribute__((packed)) fs_superblock_t;

static fs_superblock_t sb;
static int disk_present = 0;

static void k_strcpy(char* dst, const char* src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static int k_streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static int sb_read(void) {
    uint8_t buf[512];
    if (!ata_read_sector(0, FS_SUPERBLOCK_LBA, buf)) return 0;
    __builtin_memcpy(&sb, buf, sizeof(fs_superblock_t) > 512 ? 512 : sizeof(fs_superblock_t));
    return 1;
}

static int sb_write(void) {
    uint8_t buf[512];
    for (int i = 0; i < 512; i++) buf[i] = 0;
    __builtin_memcpy(buf, &sb, sizeof(fs_superblock_t) > 512 ? 512 : sizeof(fs_superblock_t));
    return ata_write_sector(0, FS_SUPERBLOCK_LBA, buf);
}

int fs_init(void) {
    disk_present = 0;
    if (!sb_read()) return 0;

    if (sb.magic != FS_MAGIC) {
        // Диск ещё не размечен под MiniOS - готовим пустую таблицу в памяти.
        // Реальная запись на диск (форматирование) произойдёт при первом fs_save.
        sb.magic = FS_MAGIC;
        sb.file_count = 0;
        for (int i = 0; i < FS_MAX_FILES; i++) sb.slots[i].used = 0;
        return 1;
    }

    disk_present = 1;
    return 1;
}

int fs_is_disk_present(void) {
    return disk_present;
}

static int find_slot(const char* name) {
    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (sb.slots[i].used && k_streq(sb.slots[i].name, name)) return i;
    }
    return -1;
}

static int alloc_slot(void) {
    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (!sb.slots[i].used) return i;
    }
    return -1;
}

int fs_save(const char* name, const char* data, int len) {
    if (len < 0) len = 0;
    if (len > FS_SLOT_BYTES - 1) len = FS_SLOT_BYTES - 1;

    int slot = find_slot(name);
    if (slot < 0) slot = alloc_slot();
    if (slot < 0) return 0; // все слоты заняты

    uint32_t base_lba = FS_DATA_START_LBA + (uint32_t)slot * FS_SLOT_SECTORS;
    uint8_t buf[512];
    int remaining = len;
    const char* src = data;

    for (int s = 0; s < FS_SLOT_SECTORS; s++) {
        int chunk = remaining > 512 ? 512 : remaining;
        for (int i = 0; i < 512; i++) buf[i] = 0;
        if (chunk > 0) {
            for (int i = 0; i < chunk; i++) buf[i] = (uint8_t)src[i];
        }
        if (!ata_write_sector(0, base_lba + s, buf)) return 0;
        src += chunk;
        remaining -= chunk;
        if (remaining < 0) remaining = 0;
    }

    k_strcpy(sb.slots[slot].name, name, FS_NAME_MAX);
    sb.slots[slot].length = (uint32_t)len;
    sb.slots[slot].used = 1;
    sb.file_count++;

    disk_present = sb_write();
    return disk_present;
}

int fs_load(const char* name, char* buf, int max_len) {
    int slot = find_slot(name);
    if (slot < 0) return -1;

    uint32_t base_lba = FS_DATA_START_LBA + (uint32_t)slot * FS_SLOT_SECTORS;
    uint32_t len = sb.slots[slot].length;
    if ((int)len > max_len - 1) len = max_len - 1;

    uint8_t sector[512];
    uint32_t copied = 0;
    for (int s = 0; s < FS_SLOT_SECTORS && copied < len; s++) {
        if (!ata_read_sector(0, base_lba + s, sector)) break;
        uint32_t chunk = len - copied;
        if (chunk > 512) chunk = 512;
        for (uint32_t i = 0; i < chunk; i++) buf[copied + i] = (char)sector[i];
        copied += chunk;
    }
    buf[copied] = 0;
    return (int)copied;
}

const char* fs_name_at(int i) {
    if (i < 0 || i >= FS_MAX_FILES || !sb.slots[i].used) return 0;
    return sb.slots[i].name;
}
