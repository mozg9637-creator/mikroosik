#ifndef BOOTSCREEN_H
#define BOOTSCREEN_H
#include "../drivers/gfx.h"

#define BOOT_OK   0
#define BOOT_WARN 1
#define BOOT_FAIL 2
#define BOOT_SKIP 3   // необязательный компонент отсутствует - не ошибка

void bootscreen_init(gfx_context_t* g, int total_steps);
void bootscreen_step(const char* label, int status, const char* detail);
void bootscreen_done(int fails, int warns);

#endif
