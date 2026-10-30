/* Минимальная замена <string.h> для сборки Manjo внутри MiniOS (без libc).
 * Реализации - в kernel/manjo/mjlibc.c. Этот заголовок ставится первым
 * в пути поиска (-Ikernel/manjo/shim) только при компиляции файлов Manjo,
 * так что он не мешает остальному ядру. */
#ifndef MJ_SHIM_STRING_H
#define MJ_SHIM_STRING_H
#include <stddef.h>

size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
void  *memcpy(void *dst, const void *src, size_t n);
void  *memset(void *dst, int c, size_t n);

#endif
