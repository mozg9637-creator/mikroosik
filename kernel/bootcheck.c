#include "bootcheck.h"
#include "bootscreen.h"
#include "multiboot2.h"
#include "console_ext.h"
#include "pmm.h"
#include "heap.h"
#include "pit.h"
#include "ata.h"
#include "fs.h"
#include "fat32.h"
#include "vfs.h"
#include "bbbd.h"
#include "io.h"
#include "sound.h"
#include "manjo/mj_platform.h"
#include "../gui/settings.h"

extern char kernel_end[];

/* ---- мини-конструктор строк для подписей ---- */
static char d[80]; static int dn;
static void rs(void) { dn = 0; d[0] = 0; }
static void ps(const char* s) { while (*s && dn < 78) d[dn++] = *s++; d[dn] = 0; }
static void pd(uint32_t v) { char b[12]; int i = 11; b[i] = 0; if (!v) b[--i] = '0'; while (v) { b[--i] = (char)('0' + v % 10); v /= 10; } ps(&b[i]); }

static int g_fails, g_warns;
static void step(const char* label, int st) {
    if (st == BOOT_FAIL) g_fails++; else if (st == BOOT_WARN) g_warns++;
    bootscreen_step(label, st, d);
}

static int ata_rd(uint32_t lba, uint8_t* b) { return ata_read_sector(0, lba, b); }
static int ata_wr(uint32_t lba, const uint8_t* b) { return ata_write_sector(0, lba, b); }

/* Самотест кучи: блоки разного размера, проверка содержимого, освобождение, целостность. */
static int heap_selftest(void) {
    enum { N = 48 };
    static void* p[N]; static uint32_t sz[N];
    heap_stats_t a, b; heap_get_stats(&a);
    for (int i = 0; i < N; i++) {
        sz[i] = 16u + (uint32_t)i * 97u; p[i] = kmalloc(sz[i]);
        if (!p[i]) return 0;
        for (uint32_t k = 0; k < sz[i]; k++) ((uint8_t*)p[i])[k] = (uint8_t)(i * 7 + k);
    }
    for (int i = 0; i < N; i++)
        for (uint32_t k = 0; k < sz[i]; k++) if (((uint8_t*)p[i])[k] != (uint8_t)(i * 7 + k)) return 0;
    for (int i = 0; i < N; i += 2) kfree(p[i]);
    for (int i = 1; i < N; i += 2) kfree(p[i]);
    heap_get_stats(&b);
    return heap_check() == 0 && b.used == a.used && b.blocks == a.blocks;
}

static char g_cap[128]; static int g_capn;
static void cap_print(void* ctx, const char* s) { (void)ctx; while (*s && g_capn < 126) g_cap[g_capn++] = *s++; g_cap[g_capn] = 0; }
static int has_str(const char* h, const char* n) {
    for (; *h; h++) { int i = 0; while (n[i] && h[i] == n[i]) i++; if (!n[i]) return 1; }
    return 0;
}

int bootcheck_run(gfx_context_t* g, void* mb2) {
    g_fails = g_warns = 0;
    bootscreen_init(g, 11);

    /* 1. CPU */
    char vendor[13]; rs();
    if (ext_cpu_vendor(vendor)) { ps(vendor); step("CPU", BOOT_OK); }
    else { ps("no CPUID (386/486 class)"); step("CPU", BOOT_WARN); }

    /* 2. Оперативная память по карте multiboot2 */
    g_ram_total_mb = (uint32_t)(mb2_total_memory_bytes(mb2) / (1024 * 1024));
    rs(); pd(g_ram_total_mb); ps(" MB detected");
    step("Memory", g_ram_total_mb < 8 ? BOOT_FAIL : g_ram_total_mb < 16 ? BOOT_WARN : BOOT_OK);

    /* 3. Менеджер памяти + куча + самотест */
    pmm_init(mb2, (uintptr_t)kernel_end);
    uint32_t want = pmm_free_frames() / 2;
    if (want > 16384) want = 16384;
    int heap_ok = 0;
    if (want >= 256) { uintptr_t base = pmm_alloc_contiguous(want); if (base) { heap_init((void*)base, (size_t)want * PMM_FRAME_SIZE); heap_ok = 1; } }
    rs();
    if (!heap_ok) { ps("heap unavailable"); step("Memory manager", BOOT_FAIL); }
    else if (!heap_selftest()) { ps("heap self-test FAILED"); step("Memory manager", BOOT_FAIL); }
    else { ps("heap "); pd(want * 4 / 1024); ps(" MB, self-test passed"); step("Memory manager", BOOT_OK); }

    /* 4. Системный таймер: тики должны идти */
    uint32_t t0 = pit_get_ticks(); pit_wait_ticks(2); uint32_t t1 = pit_get_ticks();
    rs(); ps(t1 - t0 >= 2 ? "60 Hz, ticking" : "not ticking");
    step("System timer", t1 - t0 >= 2 ? BOOT_OK : BOOT_FAIL);

    /* 5. Контроллер клавиатуры/мыши PS/2 (0xFF на порту статуса = контроллера нет) */
    int kb = inb(0x64) != 0xFF;
    rs(); ps(kb ? "PS/2 controller present" : "PS/2 controller not responding");
    step("Keyboard / mouse", kb ? BOOT_OK : BOOT_WARN);

    /* 6. Диск */
    ata_drive_info_t di; ata_identify(0, &di);
    g_disk_present = di.present; g_disk_sectors = di.sectors;
    { int i = 0; const char* src = di.present ? di.model : "not detected"; while (src[i] && i < 40) { g_disk_model[i] = src[i]; i++; } g_disk_model[i] = 0; }
    rs();
    if (di.present) { ps(di.model); ps(" ("); pd(di.sectors / 2048); ps(" MB)"); step("Disk (ATA)", BOOT_OK); }
    else { ps("none - Live session, nothing is saved"); step("Disk (ATA)", BOOT_SKIP); }

    /* 7. FAT32 + проверка файлов */
    uint32_t fat_base = 0; int fat_ok = 0;
    rs();
    if (!di.present) { ps("no disk"); step("FAT32 volume", BOOT_SKIP); }
    else {
        int r = fat32_mount(ata_rd, ata_wr);
        if (r == FAT_OK) {
            fat32_info_t fi; fat32_get_info(&fi); fat_base = fi.base_lba; fat_ok = 1;
            fat32_check_t ck; fat32_check(&ck);
            if (fi.label[0]) { ps(fi.label); ps(": "); }
            pd(ck.files); ps(" files, "); pd(ck.dirs); ps(" dirs, ");
            if (ck.errors) { pd(ck.errors); ps(" ERRORS"); } else ps("no errors");
            if (ck.truncated) ps(" (partial scan)");
            step("FAT32 files", ck.errors ? BOOT_FAIL : BOOT_OK);
        } else if (r == FAT_ERR_NOFS) { ps("no FAT32 volume (optional)"); step("FAT32 volume", BOOT_SKIP); }
        else { ps(fat32_strerror(r)); step("FAT32 volume", BOOT_FAIL); }
    }

    /* 8. Старое хранилище слотов (Блокнот, .bbbd). Не пересекается с FAT32-разделом? */
    rs();
    uint32_t legacy_end = FS_DATA_START_LBA + FS_MAX_FILES * FS_SLOT_SECTORS;
    if (!di.present) { ps("no disk"); step("Saved files", BOOT_SKIP); g_fs_disk_ready = 0; }
    else if (fat_ok && fat_base <= legacy_end) {
        ps("disabled: FAT32 partition overlaps the slot area"); step("Saved files", BOOT_WARN); g_fs_disk_ready = 0;
    } else {
        g_fs_disk_ready = fs_init();
        int n = 0;
        for (int i = 0; i < FS_MAX_FILES; i++) { const char* fn = fs_name_at(i); if (fn) { vfs_add_program(fn); n++; } }
        pd((uint32_t)n); ps(" saved file(s), writes enabled");
        step("Saved files", g_fs_disk_ready ? BOOT_OK : BOOT_WARN);
    }

    /* 9. Встроенные программы .bbbd: каждая должна читаться */
    static char prog[FS_SLOT_BYTES];
    int total = bbbd_builtin_count_get(), good = 0;
    for (int i = 0; i < total; i++) if (bbbd_load(bbbd_builtin_name(i), prog, sizeof prog) > 0) good++;
    rs(); pd((uint32_t)good); ps(" of "); pd((uint32_t)total); ps(" built-in programs verified");
    step("System files", (total > 0 && good == total) ? BOOT_OK : BOOT_FAIL);

    /* 10. Интерпретатор Manjo: считаем 6*7 */
    g_capn = 0; g_cap[0] = 0;
    mj_run_source("let a = 6; print(a * 7);", cap_print, 0);
    rs(); ps(has_str(g_cap, "42") ? "self-test passed (6*7=42)" : "self-test FAILED");
    step("Manjo runtime", has_str(g_cap, "42") ? BOOT_OK : BOOT_FAIL);

    /* 11. Звук */
    rs();
    if (snd_init()) { ps(snd_device()); ps(", 48 kHz stereo"); step("Sound", BOOT_OK); }
    else { ps("no AC'97 card - PC speaker only"); step("Sound", BOOT_SKIP); }

    bootscreen_done(g_fails, g_warns);
    return g_fails;
}
