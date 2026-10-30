#include "bootscreen.h"
#include "../drivers/font8x8.h"
#include "pit.h"
#include "sound.h"

#define MAX_LINES 14
#define COL_BG_TOP 0x0B1020
#define COL_BG_BOT 0x1B2838
#define COL_WARN   0xFFC857
#define COL_DIM    0x7F8CA3

typedef struct { const char* label; char detail[72]; int st; } line_t;

static gfx_context_t* G;
static line_t L[MAX_LINES];
static int nl, total, done_steps;
static const char* g_summary = "";
static uint32_t g_summary_col = COLOR_WHITE;

static int slen(const char* s) { int n = 0; while (s[n]) n++; return n; }

static void text_scaled(int x, int y, const char* s, int scale, uint32_t col) {
    for (; *s; s++, x += 8 * scale) {
        char ch = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s;
        const uint8_t* gl = font8x8_basic[(uint8_t)ch & 127];
        for (int r = 0; r < 8; r++)
            for (int c = 0; c < 8; c++)
                if (gl[r] & (0x80 >> c)) gfx_fill_rect(G, x + c * scale, y + r * scale, scale, scale, col);
    }
}

static void render(void) {
    int w = (int)G->width, h = (int)G->height;
    gfx_fill_gradient_v(G, 0, 0, w, h, COL_BG_TOP, COL_BG_BOT);

    int scale = w >= 1000 ? 8 : 6;
    const char* title = "MiniOS";
    int tx = (w - slen(title) * 8 * scale) / 2, ty = h / 12;
    text_scaled(tx + 3, ty + 3, title, scale, 0x05080F);          // тень
    text_scaled(tx, ty, title, scale, COLOR_WHITE);
    const char* sub = "Beta 1.1";
    text_scaled((w - slen(sub) * 16) / 2, ty + 8 * scale + 12, sub, 2, COLOR_ACCENT);

    int pw = w > 700 ? 640 : w - 40, ph = MAX_LINES * 18 + 20;
    int px = (w - pw) / 2, py = ty + 8 * scale + 52;
    gfx_fill_rounded_rect(G, px, py, pw, ph, 10, 0x121A29);
    for (int i = 0; i < nl; i++) {
        int y = py + 12 + i * 18;
        const char* tag; uint32_t col;
        switch (L[i].st) {
        case BOOT_OK:   tag = "[ OK ]"; col = COLOR_ACCENT; break;
        case BOOT_WARN: tag = "[WARN]"; col = COL_WARN; break;
        case BOOT_FAIL: tag = "[FAIL]"; col = COLOR_DANGER; break;
        default:        tag = "[ -- ]"; col = COL_DIM; break;
        }
        gfx_draw_string(G, px + 14, y, tag, col);
        gfx_draw_string(G, px + 14 + 56, y, L[i].label, COLOR_WHITE);
        gfx_draw_string(G, px + 14 + 56 + 22 * 8, y, L[i].detail, COL_DIM);
    }

    int by = py + ph + 20, bw = pw, bh = 14;
    gfx_fill_rounded_rect(G, px, by, bw, bh, 6, 0x121A29);
    int fill = total > 0 ? (bw - 4) * done_steps / total : 0;
    if (fill > 0) gfx_fill_rounded_rect(G, px + 2, by + 2, fill, bh - 4, 5, COLOR_ACCENT);
    const char* st = g_summary[0] ? g_summary : "Checking system...";
    gfx_draw_string(G, px + (pw - slen(st) * 8) / 2, by + bh + 12, st, g_summary[0] ? g_summary_col : COL_DIM);
    gfx_swap_buffers(G);
}

void bootscreen_init(gfx_context_t* g, int total_steps) {
    G = g; nl = 0; done_steps = 0; total = total_steps; g_summary = "";
    render();
}

void bootscreen_step(const char* label, int status, const char* detail) {
    if (nl < MAX_LINES) {
        line_t* l = &L[nl++];
        l->label = label; l->st = status;
        int i = 0; while (detail && detail[i] && i < 71) { l->detail[i] = detail[i]; i++; }
        l->detail[i] = 0;
    }
    done_steps++;
    render();
    if (status == BOOT_FAIL) snd_error();
    pit_wait_ticks(9);
}

void bootscreen_done(int fails, int warns) {
    done_steps = total;
    if (fails)      { g_summary = "Boot finished with errors - see above"; g_summary_col = COLOR_DANGER; }
    else if (warns) { g_summary = "System ready (with warnings)"; g_summary_col = COL_WARN; }
    else            { g_summary = "All checks passed - starting MiniOS"; g_summary_col = COLOR_ACCENT; }
    render();
    if (fails) snd_error(); else snd_boot();
    pit_wait_ticks(fails ? 150 : 40);
}
