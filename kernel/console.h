#ifndef CONSOLE_H
#define CONSOLE_H

#include "../drivers/gfx.h"

// Полноэкранная текстовая консоль с блокирующим циклом ввода. Используется
// в двух местах:
//   - kernel_main(), когда GRUB выбрал пункт меню "DOS-режима" (обычная,
//     дружелюбная консоль поверх графики, без оконного менеджера);
//   - kernel/panic.c, когда сработало аппаратное исключение CPU (экран
//     синего "смерти" с той же командной строкой для восстановления).
// Обе функции не возвращают управление - консоль работает, пока
// пользователь не наберёт reboot/shutdown.

void console_run_dos_mode(gfx_context_t* gfx) __attribute__((noreturn));

void console_run_panic(gfx_context_t* gfx, const char* title,
                        const char* line1, const char* line2) __attribute__((noreturn));

#endif
