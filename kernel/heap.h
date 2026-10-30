#ifndef HEAP_H
#define HEAP_H
#include <stddef.h>
#include <stdint.h>

// Куча ядра: first-fit, разбиение блоков, слияние соседей при free(),
// защита от double free и порчи заголовков (magic). Выравнивание 16 байт.
void  heap_init(void* base, size_t size);
int   heap_ready(void);
void* kmalloc(size_t n);
void* kcalloc(size_t n, size_t sz);
void* krealloc(void* p, size_t n);
void  kfree(void* p);

typedef struct {
    size_t total, used, free, largest_free;
    uint32_t blocks, free_blocks;
} heap_stats_t;
void heap_get_stats(heap_stats_t* s);
int  heap_check(void); // 0 = куча цела, иначе номер ошибки

#endif
