#include "taskbar.h"
#include "settings.h"
#include "calc.h"
#include "../kernel/sound.h"
#include "../kernel/power.h"
#include "../kernel/rtc.h"
#include "../kernel/panic.h"

#define TASKBAR_HEIGHT   40
#define START_BTN_WIDTH  48
#define SEARCH_X         (START_BTN_WIDTH + 6)
#define SEARCH_W         170
#define SEARCH_H         (TASKBAR_HEIGHT - 12)
#define SEARCH_MAX       16
#define TASK_BTN_WIDTH   150
#define TASK_BTN_GAP     2
#define TASKS_X          (SEARCH_X + SEARCH_W + 8)

#define TILE_W           130
#define TILE_H           110
#define TILE_GAP         6
#define TILE_COLS        3
#define START_PANEL_W    430
#define START_PANEL_PAD  20
#define START_ITEMS      6

static const uint32_t tile_color[START_ITEMS] = {
    0x0078D7, 0x00A300, 0x1E1E1E, 0xE3A21A, 0xE51400, 0x6B2FB3
};
static const char* tile_label[START_ITEMS] = {
    "Notepad", "File Manager", "CMD", "Install MiniOS", "Shutdown", "Calculator"
};

static int  start_menu_open = 0;
static int  prev_left_button = 0;
static char search_buf[SEARCH_MAX];
static int  search_len = 0;
static int  search_focus = 0;
static int  blink = 0;

static int bar_y(gfx_context_t* gfx) {
    return g_taskbar_top ? 0 : gfx->height - TASKBAR_HEIGHT;
}
static int panel_y(gfx_context_t* gfx, int panel_h) {
    return g_taskbar_top ? TASKBAR_HEIGHT : bar_y(gfx) - panel_h;
}
static uint32_t bar_bg(void)    { return g_dark_theme ? 0x1B1B1B : 0xE6E6E6; }
static uint32_t bar_text(void)  { return g_dark_theme ? COLOR_WHITE : COLOR_BLACK; }
static uint32_t btn_idle(void)  { return g_dark_theme ? 0x333333 : 0xC8C8C8; }
static uint32_t btn_hover(void) { return g_dark_theme ? 0x3C3C3C : 0xD0D0D0; }

static int streq(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void append_str(char* dst, int* pos, int max, const char* src) {
    while (*src && *pos < max - 1) { dst[(*pos)++] = *src++; }
    dst[*pos] = 0;
}
static void append_2digit(char* dst, int* pos, int max, uint8_t val) {
    char buf[3];
    buf[0] = '0' + (val / 10);
    buf[1] = '0' + (val % 10);
    buf[2] = 0;
    append_str(dst, pos, max, buf);
}

static int start_panel_h(void) {
    int rows = (START_ITEMS + TILE_COLS - 1) / TILE_COLS;
    return START_PANEL_PAD * 2 + rows * TILE_H + (rows - 1) * TILE_GAP;
}
static void tile_rect(int i, int py, int* tx, int* ty) {
    int col = i % TILE_COLS;
    int row = i / TILE_COLS;
    *tx = START_PANEL_PAD + col * (TILE_W + TILE_GAP);
    *ty = py + START_PANEL_PAD + row * (TILE_H + TILE_GAP);
}

static void draw_start_logo(gfx_context_t* gfx, int x, int y, uint32_t c) {
    gfx_fill_rect(gfx, x,     y,     7, 7, c);
    gfx_fill_rect(gfx, x + 9, y,     7, 7, c);
    gfx_fill_rect(gfx, x,     y + 9, 7, 7, c);
    gfx_fill_rect(gfx, x + 9, y + 9, 7, 7, c);
}

void taskbar_render(wm_state_t* wm, gfx_context_t* gfx) {
    int y = bar_y(gfx);
    uint32_t tc = bar_text();
    blink++;

    gfx_fill_rect(gfx, 0, y, gfx->width, TASKBAR_HEIGHT, bar_bg());

    gfx_fill_rect(gfx, 0, y, START_BTN_WIDTH, TASKBAR_HEIGHT,
                  start_menu_open ? btn_hover() : bar_bg());
    draw_start_logo(gfx, 15, y + 15, g_accent_color);

    int sy = y + (TASKBAR_HEIGHT - SEARCH_H) / 2;
    gfx_fill_rect(gfx, SEARCH_X, sy, SEARCH_W, SEARCH_H,
                  g_dark_theme ? 0x2A2A2A : 0xFFFFFF);
    if (search_focus) gfx_draw_rect(gfx, SEARCH_X, sy, SEARCH_W, SEARCH_H, g_accent_color);
    int text_y = sy + (SEARCH_H - 8) / 2;
    if (search_len == 0 && !search_focus) {
        gfx_draw_string(gfx, SEARCH_X + 8, text_y, "Search", 0x888888);
    } else {
        gfx_draw_string(gfx, SEARCH_X + 8, text_y, search_buf, tc);
    }
    if (search_focus && ((blink / 15) & 1)) {
        gfx_fill_rect(gfx, SEARCH_X + 8 + search_len * 8, text_y, 2, 8, g_accent_color);
    }

    int tx = TASKS_X;
    for (int i = 0; i < wm->window_count; i++) {
        if (!wm->windows[i].visible) continue;
        uint32_t color = (i == wm->active_window) ? 0x2D7FD3 : btn_idle();
        gfx_fill_rect(gfx, tx, y + 4, TASK_BTN_WIDTH, TASKBAR_HEIGHT - 8, color);
        gfx_draw_string(gfx, tx + 8, y + 14, wm->windows[i].title, COLOR_WHITE);
        tx += TASK_BTN_WIDTH + TASK_BTN_GAP;
    }

    rtc_time_t t;
    rtc_get_time(&t);
    char clock_str[16];
    int pos = 0;
    append_2digit(clock_str, &pos, 16, t.hours);
    append_str(clock_str, &pos, 16, ":");
    append_2digit(clock_str, &pos, 16, t.minutes);
    gfx_draw_string(gfx, gfx->width - 56, y + 14, clock_str, tc);

    if (start_menu_open) {
        int ph = start_panel_h();
        int py = panel_y(gfx, ph);
        gfx_fill_rect(gfx, 0, py, START_PANEL_W, ph, g_dark_theme ? 0x111111 : 0xF2F2F2);
        for (int i = 0; i < START_ITEMS; i++) {
            int x, ty;
            tile_rect(i, py, &x, &ty);
            gfx_fill_rect(gfx, x, ty, TILE_W, TILE_H, tile_color[i]);
            gfx_draw_string(gfx, x + 10, ty + TILE_H - 22, tile_label[i], COLOR_WHITE);
        }
    }
}

int taskbar_handle_mouse(mouse_state_t* mouse, wm_state_t* wm, gfx_context_t* gfx) {
    int y = bar_y(gfx);
    int click = mouse->left_button && !prev_left_button;
    prev_left_button = mouse->left_button;
    if (!click) return 0;

    int in_bar    = mouse->y >= y && mouse->y < y + TASKBAR_HEIGHT;
    int in_search = in_bar && mouse->x >= SEARCH_X && mouse->x < SEARCH_X + SEARCH_W;
    int in_start  = in_bar && mouse->x < START_BTN_WIDTH;

    if (!in_search) search_focus = 0;

    int ph = start_panel_h();
    int py = panel_y(gfx, ph);
    int in_panel = start_menu_open && mouse->x >= 0 && mouse->x < START_PANEL_W &&
                   mouse->y >= py && mouse->y < py + ph;

    if (in_panel) {
        for (int i = 0; i < START_ITEMS; i++) {
            int tx, ty;
            tile_rect(i, py, &tx, &ty);
            if (mouse->x < tx || mouse->x >= tx + TILE_W) continue;
            if (mouse->y < ty || mouse->y >= ty + TILE_H) continue;

            snd_click();
            start_menu_open = 0;
            if (i == 0)      wm_create_window(wm, 100, 100, 500, 400, "Notepad", WIN_TYPE_NOTEPAD);
            else if (i == 1) wm_create_window(wm, 150, 120, 420, 320, "File Manager", WIN_TYPE_FILEMANAGER);
            else if (i == 2) wm_create_window(wm, 160, 110, 480, 320, "CMD", WIN_TYPE_CMD);
            else if (i == 3) wm_create_window(wm, 120, 90, 460, 340, "Install MiniOS", WIN_TYPE_INSTALLER);
            else if (i == 4) power_shutdown();
            else if (i == 5) wm_create_window(wm, 180, 120, 380, 280, "Calculator", WIN_TYPE_CALC);
            return 1;
        }
        return 1;
    }

    if (in_start) {
        snd_click();
        start_menu_open = !start_menu_open;
        return 1;
    }

    if (in_search) {
        search_focus = 1;
        start_menu_open = 0;
        return 1;
    }

    if (start_menu_open) {
        start_menu_open = 0;
        if (!in_bar) return 0;
    }

    if (in_bar) {
        int tx = TASKS_X;
        for (int i = 0; i < wm->window_count; i++) {
            if (!wm->windows[i].visible) continue;
            if (mouse->x >= tx && mouse->x < tx + TASK_BTN_WIDTH) {
                wm_focus_window(wm, i);
                return 1;
            }
            tx += TASK_BTN_WIDTH + TASK_BTN_GAP;
        }
        return 1;
    }
    return 0;
}

int taskbar_handle_key(char c) {
    if (!search_focus) return 0;
    if (c == '\n') {
        if (streq(search_buf, "67")) panic_meme_crash();
        search_len = 0; search_buf[0] = 0;
        return 1;
    }
    if (c == '\b') {
        if (search_len > 0) { search_len--; search_buf[search_len] = 0; }
        return 1;
    }
    if (c == 27) {
        search_focus = 0; search_len = 0; search_buf[0] = 0;
        return 1;
    }
    if (c >= 32 && c < 127 && search_len < SEARCH_MAX - 1) {
        search_buf[search_len++] = c;
        search_buf[search_len] = 0;
    }
    return 1;
}
