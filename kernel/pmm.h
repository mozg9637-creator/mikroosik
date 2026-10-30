#ifndef PMM_H
#define PMM_H
#include <stdint.h>
#include <stddef.h>

#define PMM_FRAME_SIZE 4096u

// Менеджер физической памяти (битовая карта кадров 4 КБ, нижние 4 ГБ).
// Строится из карты памяти multiboot2; ядро, структура multiboot2, модули
// GRUB и первый мегабайт (BIOS/VGA) резервируются и никогда не выдаются.
void     pmm_init(void* mb2_info, uintptr_t kernel_end);
int      pmm_ready(void);
uintptr_t pmm_alloc_frame(void);                    // 0 = нет памяти
uintptr_t pmm_alloc_contiguous(uint32_t frames);    // 0 = нет такого куска
void     pmm_free_frame(uintptr_t addr);
void     pmm_free_range(uintptr_t addr, uint32_t frames);
uint32_t pmm_total_frames(void);                    // всего доступных ОС
uint32_t pmm_free_frames(void);

#endif
