#ifndef BOOTINFO_H
#define BOOTINFO_H

// Указатель на Multiboot2-структуру, полученный kernel_main() при запуске.
// Нужен для self-install (kernel/selfinstall.c), который через него находит
// MODULE-тег с копией байт собственного ядра (см. kernel/multiboot2.h).
extern void* g_mb2_info_addr;

#endif
