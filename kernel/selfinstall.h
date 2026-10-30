#ifndef SELFINSTALL_H
#define SELFINSTALL_H
#include <stdint.h>

// Настоящая установка MiniOS на диск ИЗНУТРИ работающего Live-сеанса -
// без пересборки на отдельной машине. Пишет три вещи подряд на выбранный
// ATA-диск, каждый сектор реально читается обратно и сверяется:
//
//   LBA 0                    - boot/mbr.asm (512 байт, свой загрузчик, не GRUB)
//   LBA 1 .. STAGE2_SECTORS  - boot/stage2.asm (реальный режим -> VBE -> A20
//                               -> protected mode -> парсинг ELF -> прыжок)
//   LBA (1+STAGE2_SECTORS)+  - те же самые байты kernel.bin, что сейчас
//                               исполняются как этот самый Live-сеанс,
//                               полученные через Multiboot2 MODULE-тег
//                               (см. kernel/multiboot2.h, mb2_find_module),
//                               а не с диска и не по сети.
//
// После успешной установки диск становится полностью самостоятельно
// загрузочным - GRUB/ISO/флешка больше не нужны.
//
// ВАЖНО: это ВСЕГДА полностью перезаписывает LBA 0 (таблицу разделов)
// выбранного диска. Любая существующая ОС на этом диске становится
// незагружаемой. Код настоящий и протестирован через компиляцию и
// линковку, но НЕ проверен на реальном железе - см. предупреждения в
// интерфейсе установщика и в сопроводительном ответе.

#define SELFINSTALL_STAGE2_SECTORS 64
#define SELFINSTALL_KERNEL_LBA (1 + SELFINSTALL_STAGE2_SECTORS)

typedef enum {
    SELFINSTALL_STAGE_MBR,
    SELFINSTALL_STAGE_STAGE2,
    SELFINSTALL_STAGE_KERNEL,
    SELFINSTALL_STAGE_DONE
} selfinstall_stage_t;

typedef struct {
    int drive;
    selfinstall_stage_t stage;
    uint32_t sector_in_stage;

    int module_found;          // нашли ли реальные байты своего ядра через MB2 module-тег
    uint32_t kernel_mod_start; // физический адрес начала модуля в памяти
    uint32_t kernel_bytes;     // размер найденного модуля в байтах
    uint32_t kernel_sectors;   // ceil(kernel_bytes / 512)

    int failed;
} selfinstall_state_t;

// mb2_info_addr - тот же указатель, что kernel_main получил от загрузчика
// (сохраняется в kernel.c в глобальную g_mb2_info_addr).
void selfinstall_init(selfinstall_state_t* st, int drive, void* mb2_info_addr);

// Сколько всего секторов будет записано (для прогресс-бара). Известно
// сразу после init, даже до первого шага.
uint32_t selfinstall_total_sectors(const selfinstall_state_t* st);
uint32_t selfinstall_sectors_done(const selfinstall_state_t* st);

// Выполняет ОДНУ настоящую запись+чтение-проверку сектора.
// Возвращает: 1 = записали, есть ещё; 0 = всё готово; -1 = реальная ошибка ATA.
int selfinstall_step(selfinstall_state_t* st);

#endif
