#ifndef MJ_SHIM_STDLIB_H
#define MJ_SHIM_STDLIB_H
#include <stddef.h>

void  *malloc(size_t n);
void  *realloc(void *p, size_t n);
void   free(void *p);
double atof(const char *s);
void  *calloc(size_t n, size_t sz);
int    rand(void);
void   srand(unsigned seed);
#define RAND_MAX 32767

#endif
