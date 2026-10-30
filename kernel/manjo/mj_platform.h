#ifndef MJ_PLATFORM_H
#define MJ_PLATFORM_H
#include "../console_cmd.h"

/* Разбирает и выполняет исходник Manjo (например, содержимое .bbbd файла),
 * печатая весь вывод (print()-ы скрипта, а также ошибки разбора/выполнения)
 * через print/ctx - тот же callback, что использует console_cmd_execute. */
void mj_run_source(const char *src, console_print_fn print, void *ctx);

#endif
