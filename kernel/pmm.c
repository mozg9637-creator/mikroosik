#include "pmm.h"
#include "multiboot2.h"

#define MAX_FRAMES (1u << 20) /* 4 ГБ / 4 КБ */

static uint32_t g_bitmap[MAX_FRAMES / 32]; /* бит=1 - кадр занят/недоступен */
static uint32_t g_total, g_free, g_hint;
static int g_ready;

static inline int  bit_get(uint32_t i) { return (g_bitmap[i >> 5] >> (i & 31)) & 1; }
static inline void bit_set(uint32_t i) { g_bitmap[i >> 5] |= 1u << (i & 31); }
static inline void bit_clr(uint32_t i) { g_bitmap[i >> 5] &= ~(1u << (i & 31)); }

static void release_range(uint64_t base, uint64_t len) {
    uint64_t start = (base + PMM_FRAME_SIZE - 1) >> 12;
    uint64_t end = (base + len) >> 12;
    if (end > MAX_FRAMES) end = MAX_FRAMES;
    for (uint64_t f = start; f < end; f++) {
        if (bit_get((uint32_t)f)) { bit_clr((uint32_t)f); g_free++; g_total++; }
    }
}

static void reserve_range(uint64_t base, uint64_t len) {
    uint64_t start = base >> 12;
    uint64_t end = (base + len + PMM_FRAME_SIZE - 1) >> 12;
    if (end > MAX_FRAMES) end = MAX_FRAMES;
    for (uint64_t f = start; f < end; f++) {
        if (!bit_get((uint32_t)f)) { bit_set((uint32_t)f); g_free--; g_total--; }
    }
}

void pmm_init(void* mb2_info, uintptr_t kernel_end) {
    for (uint32_t i = 0; i < MAX_FRAMES / 32; i++) g_bitmap[i] = 0xFFFFFFFFu;
    g_total = g_free = g_hint = 0;

    uint8_t* ptr = (uint8_t*)mb2_info;
    mb2_info_header_t* hdr = (mb2_info_header_t*)ptr;
    uint32_t info_size = hdr->total_size;

    // 1) всё, что карта памяти называет доступным
    for (uint8_t* cur = ptr + 8; cur < ptr + info_size;) {
        mb2_tag_t* tag = (mb2_tag_t*)cur;
        if (tag->type == MB2_TAG_END) break;
        if (tag->type == MB2_TAG_MMAP) {
            uint32_t esz = *(uint32_t*)(cur + 8);
            for (uint8_t* e = cur + 16; e + sizeof(mb2_mmap_entry_t) <= cur + tag->size; e += esz) {
                mb2_mmap_entry_t* me = (mb2_mmap_entry_t*)e;
                if (me->type == MB2_MEMORY_AVAILABLE) release_range(me->base_addr, me->length);
            }
        }
        cur += (tag->size + 7) & ~7u;
    }

    // 2) резервируем: первый МБ, ядро, структуру multiboot2 и все модули GRUB
    reserve_range(0, 0x100000);
    reserve_range(0x100000, (uint64_t)kernel_end - 0x100000);
    reserve_range((uint64_t)(uintptr_t)mb2_info, info_size);
    for (uint8_t* cur = ptr + 8; cur < ptr + info_size;) {
        mb2_tag_t* tag = (mb2_tag_t*)cur;
        if (tag->type == MB2_TAG_END) break;
        if (tag->type == MB2_TAG_MODULE) {
            mb2_tag_module_t* m = (mb2_tag_module_t*)tag;
            reserve_range(m->mod_start, (uint64_t)m->mod_end - m->mod_start);
        }
        cur += (tag->size + 7) & ~7u;
    }
    g_ready = 1;
}

int pmm_ready(void) { return g_ready; }
uint32_t pmm_total_frames(void) { return g_total; }
uint32_t pmm_free_frames(void) { return g_free; }

uintptr_t pmm_alloc_contiguous(uint32_t n) {
    if (!g_ready || n == 0 || n > g_free) return 0;
    uint32_t run = 0, start = 0;
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        uint32_t f = (i + g_hint) % MAX_FRAMES;
        if (f == 0) { run = 0; }              /* не склеиваем конец и начало карты */
        if (bit_get(f)) { run = 0; continue; }
        if (run == 0) start = f;
        if (++run == n) {
            for (uint32_t k = 0; k < n; k++) bit_set(start + k);
            g_free -= n;
            g_hint = start + n;
            return (uintptr_t)start << 12;
        }
    }
    return 0;
}

uintptr_t pmm_alloc_frame(void) { return pmm_alloc_contiguous(1); }

void pmm_free_range(uintptr_t addr, uint32_t n) {
    uint32_t f0 = (uint32_t)(addr >> 12);
    for (uint32_t k = 0; k < n && f0 + k < MAX_FRAMES; k++) {
        if (bit_get(f0 + k)) { bit_clr(f0 + k); g_free++; }
    }
}
void pmm_free_frame(uintptr_t addr) { pmm_free_range(addr, 1); }
