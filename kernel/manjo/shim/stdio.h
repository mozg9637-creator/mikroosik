/* Минимальная замена <stdio.h>. Настоящего FILE/потоков нет - stderr/stdout
 * это просто ненулевые метки-заглушки, которые никогда не разыменовываются.
 * fprintf(stderr, ...) и snprintf(...) форматируют в буфер и, для fprintf,
 * отправляют результат в тот же вывод, что и mj_write (см. mj_platform.c) -
 * то есть ошибки парсера/интерпретатора Manjo попадают на тот же экран
 * (окно CMD или консоль DOS-режима), что и print() из скрипта. */
#ifndef MJ_SHIM_STDIO_H
#define MJ_SHIM_STDIO_H
#include <stddef.h>

typedef struct FILE FILE;
extern FILE *stderr;
extern FILE *stdout;

int snprintf(char *buf, size_t size, const char *fmt, ...);
int fprintf(FILE *stream, const char *fmt, ...);

#endif
