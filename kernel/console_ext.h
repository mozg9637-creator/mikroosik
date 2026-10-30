#ifndef CONSOLE_EXT_H
#define CONSOLE_EXT_H
#include "console_cmd.h"
// Расширенные команды Beta 1.1. Возвращает 1, если команда обработана.
int console_ext_execute(const char* line, console_print_fn print, void* ctx);
// Строка производителя CPU (CPUID) в out[13]; 0, если CPUID недоступен.
int ext_cpu_vendor(char* out13);
void console_ext_help(console_print_fn print, void* ctx);
#endif
