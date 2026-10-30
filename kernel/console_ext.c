#include "console_ext.h"
#include "version.h"
#include "pit.h"
#include "rtc.h"
#include "fs.h"
#include "bootinfo.h"
#include "pmm.h"
#include "heap.h"
#include "fat32.h"
#include "sound.h"
#include "ac97.h"
#include "wav.h"
#include "pci.h"
#include <stdint.h>

static int sw(const char* s, const char* p) { while (*p) { if (*s++ != *p++) return 0; } return 1; }
static int eq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int len(const char* s) { int n = 0; while (s[n]) n++; return n; }

static void dec(console_print_fn p, void* c, uint32_t v) {
    char b[12]; int i = 11; b[i--] = 0;
    if (!v) b[i--] = '0';
    while (v && i >= 0) { b[i--] = '0' + v % 10; v /= 10; }
    p(c, &b[i + 1]);
}
static void sdec(console_print_fn p, void* c, int32_t v) {
    if (v < 0) { p(c, "-"); dec(p, c, (uint32_t)(-(int64_t)v)); } else dec(p, c, (uint32_t)v);
}
static void hex(console_print_fn p, void* c, uint32_t v, int digits) {
    char b[9]; static const char* H = "0123456789ABCDEF";
    for (int i = 0; i < digits; i++) b[i] = H[(v >> (4 * (digits - 1 - i))) & 15];
    b[digits] = 0; p(c, b);
}
static void two(console_print_fn p, void* c, uint32_t v) { if (v < 10) p(c, "0"); dec(p, c, v); }

/* ---- calc: целочисленные выражения + - * / % и скобки ---- */
static const char* g_ep; static int g_err;
static int32_t expr(void);
static void ws(void) { while (*g_ep == ' ') g_ep++; }
static int32_t atom(void) {
    ws();
    if (*g_ep == '(') { g_ep++; int32_t v = expr(); ws(); if (*g_ep == ')') g_ep++; else g_err = 1; return v; }
    if (*g_ep == '-') { g_ep++; return -atom(); }
    if (*g_ep < '0' || *g_ep > '9') { g_err = 1; return 0; }
    int32_t v = 0;
    while (*g_ep >= '0' && *g_ep <= '9') v = v * 10 + (*g_ep++ - '0');
    return v;
}
static int32_t term(void) {
    int32_t v = atom();
    for (;;) {
        ws(); char o = *g_ep;
        if (o != '*' && o != '/' && o != '%') return v;
        g_ep++; int32_t r = atom();
        if (o == '*') v *= r;
        else if (r == 0) { g_err = 2; return 0; }
        else v = (o == '/') ? v / r : v % r;
    }
}
static int32_t expr(void) {
    int32_t v = term();
    for (;;) {
        ws(); char o = *g_ep;
        if (o != '+' && o != '-') return v;
        g_ep++; int32_t r = term();
        v = (o == '+') ? v + r : v - r;
    }
}

static uint32_t g_rng = 0x1234ABCDu;
static uint32_t rnd(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

static int parse_u(const char* s, uint32_t* out) {
    uint32_t v = 0; int any = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        for (; *s; s++) {
            int d = (*s >= '0' && *s <= '9') ? *s - '0' : (*s >= 'a' && *s <= 'f') ? *s - 'a' + 10 : (*s >= 'A' && *s <= 'F') ? *s - 'A' + 10 : -1;
            if (d < 0) return 0;
            v = v * 16 + d; any = 1;
        }
    } else for (; *s; s++) { if (*s < '0' || *s > '9') return 0; v = v * 10 + (*s - '0'); any = 1; }
    *out = v; return any;
}

static void cpuid(uint32_t leaf, uint32_t* r) {
    __asm__ volatile ("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0));
}
static int has_cpuid(void) {
    uint32_t a, b;
    __asm__ volatile ("pushfl; pushfl; popl %0; movl %0,%1; xorl $0x200000,%0; pushl %0; popfl; pushfl; popl %0; popfl"
                      : "=&r"(a), "=&r"(b) : : "cc");
    return ((a ^ b) & 0x200000) != 0;
}
int ext_cpu_vendor(char* out) {
    if (!has_cpuid()) return 0;
    uint32_t r[4]; cpuid(0, r);
    *(uint32_t*)&out[0] = r[1]; *(uint32_t*)&out[4] = r[3]; *(uint32_t*)&out[8] = r[2]; out[12] = 0;
    return 1;
}
static void cmd_cpu(console_print_fn p, void* c) {
    if (!has_cpuid()) { p(c, "CPU: pre-CPUID (386/early 486)\n"); return; }
    uint32_t r[4]; char v[13];
    cpuid(0, r);
    *(uint32_t*)&v[0] = r[1]; *(uint32_t*)&v[4] = r[3]; *(uint32_t*)&v[8] = r[2]; v[12] = 0;
    p(c, "Vendor:   "); p(c, v); p(c, "\n");
    uint32_t maxext; cpuid(0x80000000u, r); maxext = r[0];
    if (maxext >= 0x80000004u) {
        char brand[49];
        for (int i = 0; i < 3; i++) { cpuid(0x80000002u + i, r); for (int j = 0; j < 4; j++) *(uint32_t*)&brand[i * 16 + j * 4] = r[j]; }
        brand[48] = 0; const char* b = brand; while (*b == ' ') b++;
        p(c, "Model:    "); p(c, b); p(c, "\n");
    }
    cpuid(1, r);
    p(c, "Features:  "); 
    if (r[3] & (1u << 4))  p(c, "tsc ");
    if (r[3] & (1u << 6))  p(c, "pae ");
    if (r[3] & (1u << 23)) p(c, "mmx ");
    if (r[3] & (1u << 25)) p(c, "sse ");
    if (r[3] & (1u << 26)) p(c, "sse2 ");
    if (r[2] & 1u)         p(c, "sse3 ");
    p(c, "\n");
}

static void cmd_hexdump(console_print_fn p, void* c, const char* name) {
    static char buf[1024];
    int n = fs_load(name, buf, sizeof(buf));
    if (n < 0) { p(c, "File not found (or no disk).\n"); return; }
    if (n > 256) n = 256;
    for (int i = 0; i < n; i += 16) {
        hex(p, c, (uint32_t)i, 4); p(c, "  ");
        for (int j = 0; j < 16 && i + j < n; j++) { hex(p, c, (uint8_t)buf[i + j], 2); p(c, " "); }
        p(c, "\n");
    }
}

static void cmd_wc(console_print_fn p, void* c, const char* name) {
    static char buf[FS_SLOT_BYTES];
    int n = fs_load(name, buf, sizeof(buf) - 1);
    if (n < 0) { p(c, "File not found (or no disk).\n"); return; }
    uint32_t lines = 0, words = 0; int in = 0;
    for (int i = 0; i < n; i++) {
        if (buf[i] == '\n') lines++;
        if (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\t') in = 0; else if (!in) { in = 1; words++; }
    }
    dec(p, c, lines); p(c, " lines, "); dec(p, c, words); p(c, " words, "); dec(p, c, (uint32_t)n); p(c, " bytes\n");
}

static void map_text(console_print_fn p, void* c, const char* s, int mode) {
    char out[2] = {0, 0};
    if (mode == 2) { for (int i = len(s) - 1; i >= 0; i--) { out[0] = s[i]; p(c, out); } }
    else for (; *s; s++) {
        out[0] = *s;
        if (mode == 0 && out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
        if (mode == 1 && out[0] >= 'A' && out[0] <= 'Z') out[0] += 32;
        p(c, out);
    }
    p(c, "\n");
}


static void cmd_mem(console_print_fn p, void* c) {
    p(c, "Physical memory (managed): "); dec(p, c, pmm_total_frames() * 4 / 1024); p(c, " MB, free ");
    dec(p, c, pmm_free_frames() * 4 / 1024); p(c, " MB\n");
    heap_stats_t h; heap_get_stats(&h);
    if (!heap_ready()) { p(c, "Kernel heap: not available\n"); return; }
    p(c, "Kernel heap: "); dec(p, c, (uint32_t)(h.total / 1024)); p(c, " KB total, ");
    dec(p, c, (uint32_t)(h.used / 1024)); p(c, " KB used, ");
    dec(p, c, (uint32_t)(h.free / 1024)); p(c, " KB free (largest ");
    dec(p, c, (uint32_t)(h.largest_free / 1024)); p(c, " KB), blocks: ");
    dec(p, c, h.blocks); p(c, "\n");
}

/* Нагрузочный тест кучи: 200 случайных блоков с проверкой содержимого. */
static void cmd_memtest(console_print_fn p, void* c) {
    if (!heap_ready()) { p(c, "Kernel heap not available\n"); return; }
    enum { N = 200 };
    static void* ptr[N]; static uint32_t sz[N];
    heap_stats_t before, after; heap_get_stats(&before);
    uint32_t bad = 0, fail = 0;
    g_rng ^= pit_get_ticks() * 2654435761u;
    for (int i = 0; i < N; i++) {
        sz[i] = 1 + rnd() % 4096; ptr[i] = kmalloc(sz[i]);
        if (!ptr[i]) { fail++; continue; }
        for (uint32_t k = 0; k < sz[i]; k++) ((uint8_t*)ptr[i])[k] = (uint8_t)(i + k);
    }
    for (int i = 0; i < N; i++) {
        if (!ptr[i]) continue;
        for (uint32_t k = 0; k < sz[i]; k++) if (((uint8_t*)ptr[i])[k] != (uint8_t)(i + k)) { bad++; break; }
    }
    for (int i = 0; i < N; i += 2) { kfree(ptr[i]); ptr[i] = 0; }
    for (int i = 1; i < N; i += 2) { kfree(ptr[i]); ptr[i] = 0; }
    heap_get_stats(&after);
    int chk = heap_check();
    p(c, "alloc failures: "); dec(p, c, fail); p(c, ", corrupted blocks: "); dec(p, c, bad);
    p(c, ", heap check: "); p(c, chk == 0 ? "OK" : "FAILED"); 
    p(c, ", leaked: "); dec(p, c, (uint32_t)(after.used - before.used)); p(c, " bytes\n");
    p(c, (bad == 0 && chk == 0 && after.used == before.used) ? "memtest PASSED\n" : "memtest FAILED\n");
}

/* ---------- FAT32 ---------- */
typedef struct { console_print_fn p; void* c; } pc_t;
static void fls_cb(const char* name, uint32_t size, int is_dir, void* v) {
    pc_t* x = (pc_t*)v;
    if (is_dir) x->p(x->c, "  <DIR>      "); else { x->p(x->c, "  "); char b[12]; int i = 11; b[i] = 0; uint32_t s = size; if (!s) b[--i] = '0'; while (s) { b[--i] = (char)('0' + s % 10); s /= 10; } int pad = 9 - (11 - i); while (pad-- > 0) x->p(x->c, " "); x->p(x->c, &b[i]); x->p(x->c, "  "); }
    x->p(x->c, name); x->p(x->c, "\n");
}
static int fat_need(console_print_fn p, void* c) {
    if (fat32_mounted()) return 1;
    p(c, "No FAT32 volume mounted (attach a FAT32 disk and reboot).\n"); return 0;
}
static void fat_err(console_print_fn p, void* c, int r) { p(c, "Error: "); p(c, fat32_strerror(r)); p(c, "\n"); }

static int cmd_fat(const char* line, console_print_fn p, void* c) {
    if (eq(line, "fat")) {
        if (!fat_need(p, c)) return 1;
        fat32_info_t i; fat32_get_info(&i);
        p(c, "Volume:  "); p(c, i.label[0] ? i.label : "(no label)"); p(c, "\nStart:   LBA "); dec(p, c, i.base_lba);
        p(c, "\nCluster: "); dec(p, c, i.cluster_bytes); p(c, " bytes\nSize:    ");
        dec(p, c, i.total_clusters * (i.cluster_bytes / 1024) / 1024); p(c, " MB, free ");
        dec(p, c, i.free_clusters * (i.cluster_bytes / 1024) / 1024); p(c, " MB\n");
    } else if (eq(line, "fls") || sw(line, "fls ")) {
        if (!fat_need(p, c)) return 1;
        pc_t x = { p, c }; int r = fat32_list(line[3] ? line + 4 : "/", fls_cb, &x);
        if (r < 0) fat_err(p, c, r); else if (r == 0) p(c, "  (empty)\n");
    } else if (sw(line, "fcat ")) {
        if (!fat_need(p, c)) return 1;
        static char buf[2049]; uint32_t size = 0; int r = fat32_read(line + 5, buf, 2048, &size);
        if (r < 0) fat_err(p, c, r); else { buf[r] = 0; p(c, buf); p(c, "\n"); if (size > 2048) p(c, "... (truncated at 2048 bytes)\n"); }
    } else if (sw(line, "fwrite ")) {
        if (!fat_need(p, c)) return 1;
        const char* path = line + 7; int n = 0; while (path[n] && path[n] != ' ') n++;
        if (!path[n]) { p(c, "Usage: fwrite <path> <text>\n"); return 1; }
        static char pb[128]; if (n > 127) n = 127; for (int i = 0; i < n; i++) pb[i] = path[i]; pb[n] = 0;
        const char* text = path + n + 1; int r = fat32_write(pb, text, (uint32_t)len(text));
        if (r < 0) fat_err(p, c, r); else { p(c, "Written "); dec(p, c, (uint32_t)len(text)); p(c, " bytes to "); p(c, pb); p(c, "\n"); }
    } else if (sw(line, "fdel ")) {
        if (!fat_need(p, c)) return 1;
        int r = fat32_remove(line + 5); if (r < 0) fat_err(p, c, r); else p(c, "Deleted.\n");
    } else if (sw(line, "fmkdir ")) {
        if (!fat_need(p, c)) return 1;
        int r = fat32_mkdir(line + 7); if (r < 0) fat_err(p, c, r); else p(c, "Directory created.\n");
    } else if (eq(line, "fcheck")) {
        if (!fat_need(p, c)) return 1;
        fat32_check_t k; int r = fat32_check(&k);
        if (r < 0) { fat_err(p, c, r); return 1; }
        dec(p, c, k.files); p(c, " files, "); dec(p, c, k.dirs); p(c, " dirs, "); dec(p, c, k.bytes); p(c, " bytes, ");
        dec(p, c, k.errors); p(c, k.errors ? " ERRORS" : " errors"); p(c, k.truncated ? " (partial scan)\n" : "\n");
    } else return 0;
    return 1;
}

/* ---------- звук ---------- */
static int cmd_sound(const char* line, console_print_fn p, void* c) {
    if (eq(line, "beep") || sw(line, "beep ")) {
        uint32_t f = 880, ms = 200;
        if (line[4] == ' ') {
            const char* s = line + 5; f = 0;
            while (*s >= '0' && *s <= '9') f = f * 10 + (uint32_t)(*s++ - '0');
            while (*s == ' ') s++;
            if (*s >= '0' && *s <= '9') { ms = 0; while (*s >= '0' && *s <= '9') ms = ms * 10 + (uint32_t)(*s++ - '0'); }
            if (f < 20 || f > 20000 || ms > 5000) { p(c, "Usage: beep [20-20000 Hz] [ms up to 5000]\n"); return 1; }
        }
        if (!snd_enabled()) p(c, "(sound is muted: 'sound on')\n");
        snd_tone(f, ms);
    } else if (sw(line, "play ")) {
        if (!snd_enabled()) p(c, "(sound is muted: 'sound on')\n");
        int n = snd_play(line + 5);
        if (n < 0) p(c, "Bad note. Example: play C4 E4 G4:500 R C5   (A-G, # or b, octave 0-8, :ms, R = rest)\n");
    } else if (eq(line, "sound on")) { snd_enable(1); p(c, "Sound on.\n"); snd_ok();
    } else if (eq(line, "sound off")) { snd_enable(0); p(c, "Sound muted.\n");
    } else if (eq(line, "sound")) { p(c, snd_enabled() ? "Sound is on (sound off / beep / play / jingle)\n" : "Sound is muted (sound on)\n");
    } else if (eq(line, "jingle")) { snd_boot();
    } else return 0;
    return 1;
}

/* ---------- звук: audio / volume / wav / sfx / pci ---------- */
static void pci_cb_print(const pci_dev_t* d, void* v) {
    pc_t* x = (pc_t*)v;
    hex(x->p, x->c, d->bus, 2); x->p(x->c, ":"); hex(x->p, x->c, d->dev, 2); x->p(x->c, "."); dec(x->p, x->c, d->fn);
    x->p(x->c, "  "); hex(x->p, x->c, d->vendor, 4); x->p(x->c, ":"); hex(x->p, x->c, d->device, 4);
    x->p(x->c, "  class "); hex(x->p, x->c, d->cls, 2); x->p(x->c, "/"); hex(x->p, x->c, d->sub, 2);
    if (d->cls == 0x04 && d->sub == 0x01) x->p(x->c, "  audio (AC'97-class)");
    else if (d->cls == 0x04 && d->sub == 0x03) x->p(x->c, "  audio (Intel HDA - not supported yet)");
    x->p(x->c, "\n");
}

static int cmd_audio(const char* line, console_print_fn p, void* c) {
    if (eq(line, "audio")) {
        p(c, "Sound device: "); p(c, snd_device()); p(c, "\n");
        if (snd_hw()) { p(c, "Format: 48000 Hz, stereo, 16-bit PCM (DMA). Volume: "); dec(p, c, (uint32_t)snd_get_volume()); p(c, "%\n"); }
        else p(c, "No supported sound card found (AC'97). Using PC speaker. In QEMU: -device AC97\n");
    } else if (eq(line, "volume") || sw(line, "volume ")) {
        if (line[6] == ' ') {
            uint32_t v;
            if (!parse_u(line + 7, &v) || v > 100) { p(c, "Usage: volume 0-100\n"); return 1; }
            snd_set_volume((int)v); snd_ok();
        }
        p(c, "Volume: "); dec(p, c, (uint32_t)snd_get_volume()); p(c, "%\n");
    } else if (sw(line, "sfx ")) {
        const char* n = line + 4;
        if (eq(n, "boot")) snd_boot(); else if (eq(n, "ok")) snd_ok(); else if (eq(n, "error")) snd_error();
        else if (eq(n, "notify")) snd_notify(); else if (eq(n, "click")) snd_click(); else if (eq(n, "shutdown")) snd_shutdown();
        else p(c, "Sounds: boot ok error notify click shutdown\n");
    } else if (sw(line, "wav ")) {
        if (!snd_hw()) { p(c, "WAV needs a sound card (AC'97). See 'audio'.\n"); return 1; }
        if (!fat32_mounted()) { p(c, "WAV files are read from the FAT32 disk (none mounted).\n"); return 1; }
        uint32_t size = 0; int r = fat32_read(line + 4, 0, 0, &size);
        if (r < 0) { p(c, "Error: "); p(c, fat32_strerror(r)); p(c, "\n"); return 1; }
        if (size > 12u * 1024 * 1024) { p(c, "File too large (max 12 MB).\n"); return 1; }
        uint8_t* f = (uint8_t*)kmalloc(size + 16);
        int16_t* pcm = (int16_t*)kmalloc(1048000u * 4u);
        if (!f || !pcm) { p(c, "Not enough memory.\n"); if (f) kfree(f); if (pcm) kfree(pcm); return 1; }
        r = fat32_read(line + 4, f, size, 0);
        uint32_t frames = 0;
        const char* err = r < 0 ? fat32_strerror(r) : wav_to_pcm48(f, size, pcm, 1048000u, &frames);
        kfree(f);
        if (err) { p(c, "Error: "); p(c, err); p(c, "\n"); kfree(pcm); return 1; }
        p(c, "Playing "); dec(p, c, frames / 48000u); p(c, "."); dec(p, c, (frames % 48000u) / 4800u); p(c, " s...\n");
        snd_play_pcm48(pcm, frames, 1);
    } else if (eq(line, "pci")) {
        pc_t x = { p, c }; pci_enum(pci_cb_print, &x);
    } else return 0;
    return 1;
}

void console_ext_help(console_print_fn p, void* c) {
    p(c,
      "Beta 1.1 extras:\n"
      "  uptime            - time since boot\n"
      "  time              - current RTC time\n"
      "  cpu               - CPU vendor, model, features\n"
      "  calc <expr>       - integer math: + - * / % ( )\n"
      "  conv <number>     - show dec / hex / bin (accepts 0x..)\n"
      "  rand [max]        - pseudo-random number\n"
      "  hexdump <file>    - hex view of a saved file\n"
      "  wc <file>         - lines / words / bytes\n"
      "  upper|lower|rev <text> - text tools\n"
      "  repeat <n> <text> - print text n times\n"
      "  fat | fls [dir] | fcat <f> | fwrite <f> <text> | fdel <f> | fmkdir <d> | fcheck\n"
      "                    - FAT32 disk (write needs 8.3 names, e.g. /DOCS/NOTE.TXT)\n"
      "  audio | volume [0-100] | sfx <name> | wav <file> - sound card (AC'97), WAV from FAT32\n"
      "  beep [hz] [ms] | play <notes> | sound on|off | jingle | pci\n"
      "  mem               - physical memory + kernel heap stats\n"
      "  memtest           - heap stress test (alloc/verify/free)\n"
      "  banner            - MiniOS logo\n");
}

int console_ext_execute(const char* line, console_print_fn p, void* c) {
    if (eq(line, "uptime")) {
        uint32_t s = pit_get_ticks() / 60;
        p(c, "up "); dec(p, c, s / 3600); p(c, "h "); dec(p, c, (s / 60) % 60); p(c, "m "); dec(p, c, s % 60); p(c, "s\n");
    } else if (eq(line, "time")) {
        rtc_time_t t; rtc_get_time(&t);
        two(p, c, t.hours); p(c, ":"); two(p, c, t.minutes); p(c, ":"); two(p, c, t.seconds); p(c, "\n");
    } else if (eq(line, "cpu")) {
        cmd_cpu(p, c);
    } else if (sw(line, "calc ")) {
        g_ep = line + 5; g_err = 0; int32_t v = expr(); ws();
        if (*g_ep) g_err = g_err ? g_err : 1;
        if (g_err == 2) p(c, "Division by zero\n");
        else if (g_err) p(c, "Syntax error. Example: calc (2+3)*4\n");
        else { sdec(p, c, v); p(c, "\n"); }
    } else if (sw(line, "conv ")) {
        uint32_t v;
        if (!parse_u(line + 5, &v)) { p(c, "Usage: conv <number | 0xHEX>\n"); return 1; }
        p(c, "dec: "); dec(p, c, v); p(c, "\nhex: 0x"); hex(p, c, v, 8); p(c, "\nbin: ");
        int started = 0;
        for (int i = 31; i >= 0; i--) { int b = (v >> i) & 1; if (b) started = 1; if (started || i == 0) p(c, b ? "1" : "0"); }
        p(c, "\n");
    } else if (eq(line, "rand") || sw(line, "rand ")) {
        uint32_t m = 0; g_rng ^= pit_get_ticks() * 2654435761u;
        if (line[4] == ' ' && !parse_u(line + 5, &m)) { p(c, "Usage: rand [max]\n"); return 1; }
        dec(p, c, m ? rnd() % (m + 1) : rnd()); p(c, "\n");
    } else if (sw(line, "hexdump ")) {
        cmd_hexdump(p, c, line + 8);
    } else if (sw(line, "wc ")) {
        cmd_wc(p, c, line + 3);
    } else if (sw(line, "upper ")) { map_text(p, c, line + 6, 0);
    } else if (sw(line, "lower ")) { map_text(p, c, line + 6, 1);
    } else if (sw(line, "rev "))   { map_text(p, c, line + 4, 2);
    } else if (sw(line, "repeat ")) {
        const char* s = line + 7; uint32_t n = 0;
        while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
        if (*s == ' ') s++;
        if (n > 50) n = 50;
        for (uint32_t i = 0; i < n; i++) { p(c, s); p(c, "\n"); }
    } else if (cmd_fat(line, p, c)) {
        /* handled */
    } else if (cmd_audio(line, p, c)) {
        /* handled */
    } else if (cmd_sound(line, p, c)) {
        /* handled */
    } else if (eq(line, "mem")) {
        cmd_mem(p, c);
    } else if (eq(line, "memtest")) {
        cmd_memtest(p, c);
    } else if (eq(line, "banner")) {
        p(c, "  __  __ _       _  ___  ____\n |  \\/  (_)_ __ (_)/ _ \\/ ___|\n | |\\/| | | '_ \\| | | | \\___ \\\n | |  | | | | | | | |_| |___) |\n |_|  |_|_|_| |_|_|\\___/|____/   " MINIOS_BUILD "\n");
    } else return 0;
    return 1;
}
