#ifndef FS_H
#define FS_H
#include <stdint.h>

// Простая персистентная файловая система поверх реального ATA-диска.
// Это не FAT/ext, а компактная таблица слотов фиксированного размера -
// достаточно для сохранения текста Notepad и небольших файлов между
// перезагрузками MiniOS. Работает через ata_read_sector/ata_write_sector,
// то есть реально пишет байты на диск, подключённый к эмулятору/машине.

#define FS_MAX_FILES     8
#define FS_NAME_MAX      32
#define FS_SLOT_SECTORS  16              // 16 * 512 = 8KB на файл
#define FS_SLOT_BYTES    (FS_SLOT_SECTORS * 512)
#define FS_SUPERBLOCK_LBA 8192
#define FS_DATA_START_LBA 8200

// 1 если диск с MiniOS-разметкой был найден и данные с него загружены,
// 0 если диска нет / он ещё не отформатирован MiniOS (тогда первое
// сохранение отформатирует его).
int  fs_init(void);
int  fs_is_disk_present(void);

// Сохраняет содержимое (len байт, максимум FS_SLOT_BYTES-1) под именем name.
// Возвращает 1 при успехе.
int  fs_save(const char* name, const char* data, int len);

// Загружает файл name в buf (максимум max_len байт).
// Возвращает длину прочитанных данных, либо -1 если файл не найден.
int  fs_load(const char* name, char* buf, int max_len);

// Имя файла в слоте i (0..FS_MAX_FILES-1) или 0, если слот пуст.
const char* fs_name_at(int i);

#endif
