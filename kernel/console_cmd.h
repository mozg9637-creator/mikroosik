#ifndef CONSOLE_CMD_H
#define CONSOLE_CMD_H

// Общий обработчик команд, используемый и оконным приложением CMD (gui/cmd.c),
// и полноэкранной консолью DOS-режима/экрана BSOD (kernel/console.c).
// Все команды выполняются с полным доступом уровня ядра (ring 0) - здесь нет
// разделения прав, как и во всей остальной части MiniOS.

// Callback, которым console_cmd_execute печатает вывод команды. ctx - это
// непрозрачный указатель на состояние вызывающей стороны (окно CMD или
// консольный буфер прокрутки).
typedef void (*console_print_fn)(void* ctx, const char* s);

// Результат выполнения команды.
#define CONSOLE_CMD_OK        0  // обычная команда, вывод уже напечатан через print
#define CONSOLE_CMD_CLEAR     1  // была введена cls/clear - вызывающая сторона должна очистить экран/буфер

// Выполняет одну командную строку line (уже без завершающего \n).
// reboot/shutdown не возвращаются - управление не идёт дальше этого вызова.
int console_cmd_execute(const char* line, console_print_fn print, void* ctx);

#endif
