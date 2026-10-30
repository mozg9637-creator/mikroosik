#ifndef FAT32_H
#define FAT32_H
#include <stdint.h>

// Драйвер FAT32 (сектор 512 байт): чтение длинных имён (LFN), запись/удаление
// файлов и каталогов с именами 8.3, проверка целостности (мини-fsck).
// Диск подключается через два callback'а (ATA на железе, файл в тестах).

typedef int (*fat_read_fn)(uint32_t lba, uint8_t* buf512);        // 1 = успех
typedef int (*fat_write_fn)(uint32_t lba, const uint8_t* buf512); // 1 = успех
typedef void (*fat_list_cb)(const char* name, uint32_t size, int is_dir, void* ctx);

#define FAT_OK            0
#define FAT_ERR_IO       -1
#define FAT_ERR_NOFS     -2
#define FAT_ERR_NOTFOUND -3
#define FAT_ERR_EXISTS   -4
#define FAT_ERR_NOSPACE  -5
#define FAT_ERR_BADNAME  -6
#define FAT_ERR_ISDIR    -7
#define FAT_ERR_NOTDIR   -8
#define FAT_ERR_NOTEMPTY -9
#define FAT_ERR_RO      -10
#define FAT_ERR_CORRUPT -11

typedef struct {
    char     label[12];
    uint32_t base_lba;        // начало раздела (0 = весь диск без MBR)
    uint32_t cluster_bytes;
    uint32_t total_clusters;
    uint32_t free_clusters;
} fat32_info_t;

typedef struct {
    uint32_t files, dirs, errors, bytes;
    int truncated;            // 1 = достигнут лимит обхода
} fat32_check_t;

int         fat32_mount(fat_read_fn rd, fat_write_fn wr); // wr может быть 0 (только чтение)
int         fat32_mounted(void);
void        fat32_get_info(fat32_info_t* out);
int         fat32_list(const char* path, fat_list_cb cb, void* ctx); // число записей или ошибка
int         fat32_read(const char* path, void* buf, uint32_t max, uint32_t* file_size);
int         fat32_write(const char* path, const void* data, uint32_t len);
int         fat32_remove(const char* path);   // файл или пустой каталог
int         fat32_mkdir(const char* path);
int         fat32_check(fat32_check_t* out);
const char* fat32_strerror(int err);

#endif
