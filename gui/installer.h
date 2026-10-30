#ifndef INSTALLER_H
#define INSTALLER_H
#include "../drivers/gfx.h"
#include "../drivers/mouse.h"
#include "../kernel/selfinstall.h"

// Мастер установки MiniOS, вызывающий kernel/selfinstall.c - НАСТОЯЩУЮ
// запись собственного загрузчика (mbr.asm+stage2.asm) и копии байт
// работающего ядра (через Multiboot2 MODULE-тег) на выбранный диск.
// Это делает диск самостоятельно загрузочным без GRUB/USB/CD.
//
// ВНИМАНИЕ (см. подробности в install_step_t и в самом installer.c):
// эта установка ВСЕГДА полностью стирает LBA 0 (таблицу разделов)
// выбранного диска - любая существующая на нём ОС станет незагружаемой.
// Защита от случайного нажатия: обязательный ввод слова подтверждения.

typedef enum {
    INSTALL_STEP_WELCOME,
    INSTALL_STEP_SELECT_DISK,
    INSTALL_STEP_CONFIRM,   // требует ввода слова INSTALL с клавиатуры
    INSTALL_STEP_PROGRESS,
    INSTALL_STEP_DONE,
    INSTALL_STEP_FAILED
} install_step_t;

#define INSTALL_CONFIRM_WORD "INSTALL"
#define INSTALL_CONFIRM_MAX 16

typedef struct {
    install_step_t step;
    int selected_disk;
    int progress_timer;
    int confirm_cursor_timer;

    selfinstall_state_t selfinstall;

    char confirm_text[INSTALL_CONFIRM_MAX];
    int confirm_len;
} installer_state_t;

void installer_init(installer_state_t* inst);
void installer_render(installer_state_t* inst, gfx_context_t* gfx, int win_x, int win_y, int win_w, int win_h);
void installer_handle_click(installer_state_t* inst, int mx, int my, int win_x, int win_y, int win_w, int win_h);
void installer_handle_key(installer_state_t* inst, char c);

// Выполняет ОДИН реальный шаг self-install (вызывается по таймеру из
// gui/wm.c, пока step == INSTALL_STEP_PROGRESS). -1 = ошибка ATA,
// 0 = всё готово, 1 = записали сектор, есть ещё.
int installer_write_next_sector(installer_state_t* inst);

#endif
