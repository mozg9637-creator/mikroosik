#ifndef BOOTCHECK_H
#define BOOTCHECK_H
#include "../drivers/gfx.h"

// Экран загрузки + реальные проверки системы. Заодно выполняет инициализацию
// памяти, диска, FAT32 и встроенных программ. Возвращает число ошибок.
int bootcheck_run(gfx_context_t* g, void* mb2_info);

#endif
