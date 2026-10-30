#include "ac97.h"
#include "pci.h"
#include "io.h"
#include "heap.h"
#include "pit.h"

#define NAM_RESET   0x00
#define NAM_MASTER  0x02
#define NAM_HEADPH  0x04
#define NAM_PCM     0x18
#define PO_BDBAR    0x10
#define PO_CIV      0x14
#define PO_LVI      0x15
#define PO_SR       0x16
#define PO_CR       0x1B
#define GLOB_CNT    0x2C
#define GLOB_STA    0x30
#define CHUNK       65532u     /* отсчётов (16 бит) на запись BDL, чётное число */
#define BDL_ENTRIES 32

typedef struct { uint32_t addr; uint16_t len; uint16_t flags; } __attribute__((packed)) bdl_t;

static uint16_t nam, nabm;
static int g_ready, g_vol = 100;
static int16_t* g_buf; static bdl_t* g_bdl; static uint32_t g_frames;
static char g_name[40] = "none";

static void sc(char* d, const char* s) { while ((*d++ = *s++)) ; }

static void engine_stop(void) {
    outb((uint16_t)(nabm + PO_CR), 0);
    outb((uint16_t)(nabm + PO_CR), 0x02);                     /* reset регистров */
    for (int i = 0; i < 10000 && (inb((uint16_t)(nabm + PO_CR)) & 0x02); i++) io_wait();
}
static void free_cur(void) { if (g_buf) { kfree(g_buf); g_buf = 0; } }

int ac97_ready(void) { return g_ready; }
const char* ac97_name(void) { return g_name; }
int ac97_get_volume(void) { return g_vol; }

void ac97_set_volume(int v) {
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    g_vol = v;
    if (!g_ready) return;
    uint16_t att = (uint16_t)((100 - v) * 31 / 100);
    uint16_t reg = (uint16_t)(att | (att << 8) | (v == 0 ? 0x8000 : 0));
    outw((uint16_t)(nam + NAM_MASTER), reg);
    outw((uint16_t)(nam + NAM_HEADPH), reg);
    outw((uint16_t)(nam + NAM_PCM), 0x0808);                  /* PCM: 0 дБ */
}

typedef struct { pci_dev_t d; int found; } find_t;
static void find_cb(const pci_dev_t* d, void* v) {
    find_t* f = (find_t*)v;
    if (f->found || d->cls != 0x04 || d->sub != 0x01) return;
    uint32_t b0 = pci_read32(d->bus, d->dev, d->fn, 0x10), b1 = pci_read32(d->bus, d->dev, d->fn, 0x14);
    if ((b0 & 1) && (b1 & 1) && d->vendor == 0x8086) { f->d = *d; f->found = 1; }   /* mixer + bus master в I/O */
}

int ac97_init(void) {
    if (g_ready) return 1;
    find_t f; f.found = 0;
    pci_enum(find_cb, &f);
    if (!f.found) return 0;
    pci_dev_t* d = &f.d;
    nam = (uint16_t)(pci_read32(d->bus, d->dev, d->fn, 0x10) & 0xFFFC);
    nabm = (uint16_t)(pci_read32(d->bus, d->dev, d->fn, 0x14) & 0xFFFC);
    uint32_t cmd = pci_read32(d->bus, d->dev, d->fn, 0x04);
    pci_write32(d->bus, d->dev, d->fn, 0x04, cmd | 0x05);      /* I/O space + bus master */

    outl((uint16_t)(nabm + GLOB_CNT), 0x02);                   /* снять cold reset */
    for (int i = 0; i < 200; i++) {                            /* ждать готовности кодека (до ~200 мс) */
        if (inl((uint16_t)(nabm + GLOB_STA)) & 0x100) break;
        pit_wait_ticks(1);
    }
    outw((uint16_t)(nam + NAM_RESET), 1);
    g_bdl = (bdl_t*)kmalloc(sizeof(bdl_t) * BDL_ENTRIES);
    if (!g_bdl) return 0;
    g_ready = 1;
    ac97_set_volume(g_vol);

    char hex[] = "0123456789ABCDEF";
    sc(g_name, "Intel AC'97 (8086:");
    int n = 0; while (g_name[n]) n++;
    for (int s = 12; s >= 0; s -= 4) g_name[n++] = hex[(d->device >> s) & 15];
    g_name[n++] = ')'; g_name[n] = 0;
    return 1;
}

int ac97_playing(void) {
    if (!g_ready || !g_buf) return 0;
    return !(inw((uint16_t)(nabm + PO_SR)) & 0x0C) && g_frames;
}

void ac97_stop(void) { if (!g_ready) return; engine_stop(); free_cur(); g_frames = 0; }

int ac97_play_owned(int16_t* buf, uint32_t frames, int wait) {
    if (!g_ready || !buf || frames == 0) { if (buf) kfree(buf); return 0; }
    engine_stop(); free_cur();
    uint32_t samples = frames * 2;
    if (samples > CHUNK * BDL_ENTRIES) samples = CHUNK * BDL_ENTRIES;
    frames = samples / 2; g_frames = frames; g_buf = buf;
    uint32_t n = 0, left = samples, off = 0;
    while (left) {
        uint32_t c = left > CHUNK ? CHUNK : left;
        g_bdl[n].addr = (uint32_t)(uintptr_t)(buf + off); g_bdl[n].len = (uint16_t)c; g_bdl[n].flags = 0;
        off += c; left -= c; n++;
    }
    g_bdl[n - 1].flags = 0x8000;                               /* IOC на последнем буфере */
    outl((uint16_t)(nabm + PO_BDBAR), (uint32_t)(uintptr_t)g_bdl);
    outb((uint16_t)(nabm + PO_LVI), (uint8_t)(n - 1));
    outw((uint16_t)(nabm + PO_SR), 0x1C);
    outb((uint16_t)(nabm + PO_CR), 0x01);                      /* run */
    if (wait) {
        uint32_t ms = frames / (48u) + 300, ticks = ms * 60 / 1000 + 2;
        while (ticks--) {
            if (inw((uint16_t)(nabm + PO_SR)) & 0x0C) break;
            pit_wait_ticks(1);
        }
        pit_wait_ticks(2);                                     /* дать FIFO доиграть */
        engine_stop(); free_cur(); g_frames = 0;
    }
    return 1;
}
