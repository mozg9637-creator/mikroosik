#include <stdint.h>
#include "multiboot2.h"
#include "gdt.h"
#include "idt.h"
#include "vfs.h"
#include "pit.h"
#include "ata.h"
#include "fs.h"
#include "bootinfo.h"
#include "panic.h"
#include "console.h"
#include "bootcheck.h"
#include "power.h"
#include "../drivers/gfx.h"
#include "../drivers/keyboard.h"
#include "../drivers/mouse.h"
#include "../gui/wm.h"
#include "../gui/desktop.h"
#include "../gui/taskbar.h"
#include "../gui/cursor.h"
#include "../gui/settings.h"

void* g_mb2_info_addr = 0;

static gfx_context_t gfx;
static wm_state_t wm;
static desktop_state_t desktop;

void kernel_main(uint32_t magic, void* mb2_info_addr) {
    gdt_init();
    idt_init();

    g_mb2_info_addr = mb2_info_addr;

    mb2_tag_framebuffer_t* fb = mb2_find_framebuffer(mb2_info_addr);

    if (magic != MULTIBOOT2_BOOTLOADER_MAGIC || !fb) {
        for (;;) { __asm__ volatile ("hlt"); }
    }

    gfx_init(&gfx, fb->framebuffer_addr, fb->framebuffer_width,
              fb->framebuffer_height, fb->framebuffer_pitch, fb->framebuffer_bpp);

    // С этого момента framebuffer готов - регистрируем его для экрана
    // "синего экрана смерти" (panic.c), чтобы любое исключение CPU дальше
    // по коду (в т.ч. в GUI) показывало BSOD с командной строкой, а не
    // просто зависало/триплфолтило молча.
    panic_init(&gfx);

    keyboard_init();
    mouse_init(gfx.width, gfx.height);
    vfs_init();
    settings_load();
    pit_init(60); // стабильные ~60 кадров/сек — устраняет дёрганье мыши

    // Экран загрузки: реальные проверки (CPU, память + самотест кучи, таймер,
    // диск, FAT32 + проверка файлов, встроенные программы, Manjo, звук).
    // Заодно выполняет инициализацию памяти/диска/FAT32 - см. kernel/bootcheck.c.
    bootcheck_run(&gfx, mb2_info_addr);

    // Пункт меню GRUB "Command Line (DOS mode)" передаёт слово "console" в
    // multiboot2 cmdline (см. build/grub.cfg) - тогда вместо GUI запускается
    // полноэкранная консоль с полным доступом (теперь уже после проверок, с
    // рабочей кучей и FAT32). console_run_dos_mode() не возвращает управление.
    const char* cmdline = mb2_find_cmdline(mb2_info_addr);
    if (mb2_cmdline_contains(cmdline, "console")) {
        console_run_dos_mode(&gfx);
    }

    wm_init(&wm);
    desktop_init(&desktop);

    for (;;) {
        mouse_state_t mouse = mouse_get_state();

        int consumed = taskbar_handle_mouse(&mouse, &wm, &gfx);
        if (!consumed) {
            wm_handle_mouse(&wm, &mouse);
            desktop_handle_mouse(&desktop, &mouse, &wm);
        }
        wm_update_games(&wm, &mouse);

        char c;
        while ((c = keyboard_get_last_char()) != 0) {
            if (taskbar_handle_key(c)) continue;
            wm_handle_key(&wm, c);
        }

        desktop_draw_wallpaper(&gfx);
        if (g_fs_disk_ready) {
            gfx_draw_string(&gfx, 10, 10, "MiniOS Live - x86 - disk writes enabled (ATA)", COLOR_WHITE);
        } else {
            gfx_draw_string(&gfx, 10, 10, "MiniOS Live - x86 - no disk found, changes not saved", COLOR_WHITE);
        }

        desktop_render(&desktop, &gfx);
        wm_render(&wm, &gfx);
        taskbar_render(&wm, &gfx);
        draw_cursor(&gfx, mouse.x, mouse.y);

        gfx_swap_buffers(&gfx);

        pit_wait_ticks(1);
    }
}
