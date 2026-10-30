#ifndef MULTIBOOT2_H
#define MULTIBOOT2_H

#include <stdint.h>

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36d76289
#define MB2_TAG_CMDLINE 1
#define MB2_TAG_FRAMEBUFFER 8
#define MB2_TAG_MMAP 6
#define MB2_TAG_MODULE 3
#define MB2_TAG_END 0
#define MB2_MEMORY_AVAILABLE 1

typedef struct {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed)) mb2_info_header_t;

typedef struct {
    uint32_t type;
    uint32_t size;
} __attribute__((packed)) mb2_tag_t;

typedef struct {
    uint32_t type;
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type;
    uint16_t reserved;
} __attribute__((packed)) mb2_tag_framebuffer_t;

static inline mb2_tag_framebuffer_t* mb2_find_framebuffer(void* mb2_info_addr) {
    uint8_t* ptr = (uint8_t*)mb2_info_addr;
    mb2_info_header_t* hdr = (mb2_info_header_t*)ptr;
    uint8_t* cur = ptr + 8;
    uint8_t* end = ptr + hdr->total_size;

    while (cur < end) {
        mb2_tag_t* tag = (mb2_tag_t*)cur;
        if (tag->type == MB2_TAG_END) break;
        if (tag->type == MB2_TAG_FRAMEBUFFER) {
            return (mb2_tag_framebuffer_t*)tag;
        }
        cur += (tag->size + 7) & ~7;
    }
    return 0;
}

// Тег CMDLINE (type=1): строка, которую GRUB кладёт после пути к ядру в
// `multiboot2 /boot/kernel.bin вот-это-cmdline`. Используется, чтобы один
// и тот же kernel.bin по разному стартовал из разных пунктов меню GRUB -
// например, обычный GUI-режим против полноэкранного DOS-режима командной
// строки (см. build/grub.cfg и MB2_CMDLINE_DOS_MODE в kernel.c).
static inline const char* mb2_find_cmdline(void* mb2_info_addr) {
    uint8_t* ptr = (uint8_t*)mb2_info_addr;
    mb2_info_header_t* hdr = (mb2_info_header_t*)ptr;
    uint8_t* cur = ptr + 8;
    uint8_t* end = ptr + hdr->total_size;

    while (cur < end) {
        mb2_tag_t* tag = (mb2_tag_t*)cur;
        if (tag->type == MB2_TAG_END) break;
        if (tag->type == MB2_TAG_CMDLINE) {
            return (const char*)(cur + sizeof(mb2_tag_t));
        }
        cur += (tag->size + 7) & ~7;
    }
    return "";
}

// Небольшой helper без строковой библиотеки: есть ли подстрока needle
// в haystack. Используется для разбора cmdline (независимо от того, что
// GRUB добавит до/после нужного слова).
static inline int mb2_cmdline_contains(const char* haystack, const char* needle) {
    if (!haystack || !needle || !*needle) return 0;
    for (int i = 0; haystack[i]; i++) {
        int j = 0;
        while (needle[j] && haystack[i + j] == needle[j]) j++;
        if (!needle[j]) return 1;
    }
    return 0;
}

typedef struct {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed)) mb2_mmap_entry_t;

// Тег MODULE (type=3): GRUB кладёт сюда физические границы файла,
// загруженного директивой `module2` в grub.cfg. Мы используем это, чтобы
// получить в памяти работающего ядра БАЙТ-В-БАЙТ копию kernel.bin (тот же
// файл, что грузится и как сам мультибут-образ, и как модуль) - это и
// есть тот "исходник", который self-install пишет на реальный диск, без
// какой-либо файловой системы или сети.
typedef struct {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    // далее следует null-terminated cmdline переменной длины - не часть struct
} __attribute__((packed)) mb2_tag_module_t;

static inline mb2_tag_module_t* mb2_find_module(void* mb2_info_addr) {
    uint8_t* ptr = (uint8_t*)mb2_info_addr;
    mb2_info_header_t* hdr = (mb2_info_header_t*)ptr;
    uint8_t* cur = ptr + 8;
    uint8_t* end = ptr + hdr->total_size;

    while (cur < end) {
        mb2_tag_t* tag = (mb2_tag_t*)cur;
        if (tag->type == MB2_TAG_END) break;
        if (tag->type == MB2_TAG_MODULE) {
            return (mb2_tag_module_t*)tag;
        }
        cur += (tag->size + 7) & ~7;
    }
    return 0;
}

// Складывает размер всех "available" (type==1) областей из карты памяти
// multiboot2. Это РЕАЛЬНО обнаруженная физическая память (работает
// одинаково что для 8/16 МБ виртуальной машины, что для 16 ГБ - карта
// памяти просто перечисляет то, что действительно есть). Ядро сейчас
// 32-битное и без PAE использует только нижние адреса, но объём
// отображается честно, без выдумывания цифр.
static inline uint64_t mb2_total_memory_bytes(void* mb2_info_addr) {
    uint8_t* ptr = (uint8_t*)mb2_info_addr;
    mb2_info_header_t* hdr = (mb2_info_header_t*)ptr;
    uint8_t* cur = ptr + 8;
    uint8_t* end = ptr + hdr->total_size;
    uint64_t total = 0;

    while (cur < end) {
        mb2_tag_t* tag = (mb2_tag_t*)cur;
        if (tag->type == MB2_TAG_END) break;
        if (tag->type == MB2_TAG_MMAP) {
            uint32_t entry_size = *(uint32_t*)(cur + 8);
            uint8_t* entries_start = cur + 16;
            uint8_t* entries_end = cur + tag->size;
            for (uint8_t* e = entries_start; e + sizeof(mb2_mmap_entry_t) <= entries_end; e += entry_size) {
                mb2_mmap_entry_t* me = (mb2_mmap_entry_t*)e;
                if (me->type == MB2_MEMORY_AVAILABLE) total += me->length;
            }
        }
        cur += (tag->size + 7) & ~7;
    }
    return total;
}

#endif
