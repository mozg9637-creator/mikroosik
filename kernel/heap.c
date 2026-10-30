#include "heap.h"

#define MAGIC_USED 0xA110CA7Eu
#define MAGIC_FREE 0xF4EEB10Cu
#define ALIGN16(x) (((x) + 15u) & ~(size_t)15u)

typedef struct blk {
    uint32_t magic;
    uint32_t size;     /* размер полезной части */
    struct blk* prev;  /* физически предыдущий блок или 0 */
} blk_t;               /* 16 байт и на i386, и на x86-64 */

#define HDR sizeof(blk_t)

static uint8_t* g_base;
static uint8_t* g_end;

static blk_t* next_of(blk_t* b) {
    uint8_t* n = (uint8_t*)b + HDR + b->size;
    return n < g_end ? (blk_t*)n : 0;
}

void heap_init(void* base, size_t size) {
    uintptr_t a = ((uintptr_t)base + 15u) & ~(uintptr_t)15u;
    size -= a - (uintptr_t)base;
    size &= ~(size_t)15u;
    if (size <= HDR + 16) { g_base = g_end = 0; return; }
    g_base = (uint8_t*)a;
    g_end = g_base + size;
    blk_t* b = (blk_t*)g_base;
    b->magic = MAGIC_FREE;
    b->size = (uint32_t)(size - HDR);
    b->prev = 0;
}

int heap_ready(void) { return g_base != 0; }

void* kmalloc(size_t n) {
    if (!g_base || n == 0 || n > 0x7FFFFFF0u) return 0;
    n = ALIGN16(n);
    for (blk_t* b = (blk_t*)g_base; b; b = next_of(b)) {
        if (b->magic != MAGIC_FREE || b->size < n) continue;
        if (b->size >= n + HDR + 16) {              /* режем остаток в новый свободный блок */
            blk_t* r = (blk_t*)((uint8_t*)b + HDR + n);
            r->magic = MAGIC_FREE;
            r->size = (uint32_t)(b->size - n - HDR);
            r->prev = b;
            blk_t* after = next_of(r);
            if (after) after->prev = r;
            b->size = (uint32_t)n;
        }
        b->magic = MAGIC_USED;
        return (uint8_t*)b + HDR;
    }
    return 0;
}

void kfree(void* p) {
    if (!p || !g_base) return;
    uint8_t* q = (uint8_t*)p;
    if (q < g_base + HDR || q >= g_end) return;     /* чужой указатель */
    blk_t* b = (blk_t*)(q - HDR);
    if (b->magic != MAGIC_USED) return;             /* double free / порча */
    b->magic = MAGIC_FREE;
    blk_t* nx = next_of(b);
    if (nx && nx->magic == MAGIC_FREE) {            /* слияние с правым соседом */
        b->size += (uint32_t)(HDR + nx->size);
        blk_t* after = next_of(b);
        if (after) after->prev = b;
    }
    if (b->prev && b->prev->magic == MAGIC_FREE) {  /* слияние с левым */
        blk_t* pv = b->prev;
        pv->size += (uint32_t)(HDR + b->size);
        blk_t* after = next_of(pv);
        if (after) after->prev = pv;
    }
}

void* kcalloc(size_t n, size_t sz) {
    if (sz && n > 0x7FFFFFF0u / sz) return 0;
    size_t total = n * sz;
    uint8_t* p = (uint8_t*)kmalloc(total);
    if (p) for (size_t i = 0; i < total; i++) p[i] = 0;
    return p;
}

void* krealloc(void* p, size_t n) {
    if (!p) return kmalloc(n);
    if (n == 0) { kfree(p); return 0; }
    blk_t* b = (blk_t*)((uint8_t*)p - HDR);
    if (b->magic != MAGIC_USED) return 0;
    if (ALIGN16(n) <= b->size) return p;
    uint8_t* np = (uint8_t*)kmalloc(n);
    if (!np) return 0;
    for (uint32_t i = 0; i < b->size; i++) np[i] = ((uint8_t*)p)[i];
    kfree(p);
    return np;
}

void heap_get_stats(heap_stats_t* s) {
    s->total = s->used = s->free = s->largest_free = 0;
    s->blocks = s->free_blocks = 0;
    if (!g_base) return;
    s->total = (size_t)(g_end - g_base);
    for (blk_t* b = (blk_t*)g_base; b; b = next_of(b)) {
        s->blocks++;
        if (b->magic == MAGIC_FREE) {
            s->free += b->size; s->free_blocks++;
            if (b->size > s->largest_free) s->largest_free = b->size;
        } else s->used += b->size;
    }
}

int heap_check(void) {
    if (!g_base) return 1;
    blk_t* prev = 0;
    for (blk_t* b = (blk_t*)g_base; b; b = next_of(b)) {
        if (b->magic != MAGIC_USED && b->magic != MAGIC_FREE) return 2;
        if (b->prev != prev) return 3;
        if ((uint8_t*)b + HDR + b->size > g_end) return 4;
        if (prev && prev->magic == MAGIC_FREE && b->magic == MAGIC_FREE) return 5; /* не слиты */
        prev = b;
    }
    return 0;
}
