#include "settings.h"
#include "../kernel/fs.h"
#include "../kernel/version.h"

int      g_wallpaper_enabled = 1;
uint32_t g_accent_color      = 0x00E5A0;
int      g_dark_theme        = 1;
int      g_taskbar_top       = 0;

uint32_t g_ram_total_mb = 0;
int      g_disk_present = 0;
uint32_t g_disk_sectors = 0;
char     g_disk_model[41] = "not detected";
int      g_fs_disk_ready = 0;

static const uint32_t accent_choices[] = { 0x00E5A0, 0x2E86FF, 0xFF5C7A, 0xFFB020, 0xB86BFF };
#define NUM_ACCENTS (int)(sizeof(accent_choices) / sizeof(accent_choices[0]))

#define SETTINGS_FILE  "settings.cfg"
#define SETTINGS_MAGIC 0x494D4241u

typedef struct {
    uint32_t magic;
    uint32_t wallpaper;
    uint32_t accent;
    uint32_t dark;
    uint32_t top;
} settings_blob_t;

static int last_save_status = 0;

static void append_str(char* dst, int* pos, int max, const char* src) {
    while (*src && *pos < max - 1) { dst[(*pos)++] = *src++; }
    dst[*pos] = 0;
}
static void append_dec(char* dst, int* pos, int max, uint32_t val) {
    char buf[12]; int i = 11; buf[i--] = 0;
    if (val == 0) buf[i--] = '0';
    while (val > 0 && i >= 0) { buf[i--] = '0' + (val % 10); val /= 10; }
    append_str(dst, pos, max, &buf[i + 1]);
}

int settings_save(void) {
    settings_blob_t b;
    b.magic     = SETTINGS_MAGIC;
    b.wallpaper = g_wallpaper_enabled ? 1 : 0;
    b.accent    = g_accent_color;
    b.dark      = g_dark_theme ? 1 : 0;
    b.top       = g_taskbar_top ? 1 : 0;
    int r = fs_save(SETTINGS_FILE, (const char*)&b, (int)sizeof(b));
    last_save_status = (r > 0) ? 1 : -1;
    return last_save_status == 1;
}

int settings_load(void) {
    settings_blob_t b;
    /* fs_load leaves room for a terminating byte, so ask for one extra. */
    int n = fs_load(SETTINGS_FILE, (char*)&b, (int)sizeof(b) + 1);
    if (n < (int)sizeof(b) || b.magic != SETTINGS_MAGIC) return 0;
    g_wallpaper_enabled = b.wallpaper ? 1 : 0;
    g_accent_color      = b.accent;
    g_dark_theme        = b.dark ? 1 : 0;
    g_taskbar_top       = b.top ? 1 : 0;
    return 1;
}

#define ROW_WALL_Y    40
#define ROW_ACCENT_Y  72
#define ROW_THEME_Y   104
#define ROW_BAR_Y     132
#define ROW_INFO_Y    168
#define ROW_SAVE_Y    296

static void draw_toggle(gfx_context_t* gfx, int x, int y, int on) {
    uint32_t c = on ? g_accent_color : 0xB0B0B0;
    gfx_fill_rounded_rect(gfx, x, y, 44, 18, 8, c);
    gfx_fill_rect(gfx, x + (on ? 26 : 2), y + 2, 16, 14, COLOR_WHITE);
}

void settings_render(gfx_context_t* gfx, int x, int y, int w, int h) {
    (void)h; (void)w;
    gfx_draw_string(gfx, x + 12, y + 12, "Settings", COLOR_BLACK);

    gfx_draw_string(gfx, x + 12, y + ROW_WALL_Y, "Wallpaper:", COLOR_BLACK);
    draw_toggle(gfx, x + 110, y + ROW_WALL_Y - 4, g_wallpaper_enabled);
    gfx_draw_string(gfx, x + 162, y + ROW_WALL_Y, g_wallpaper_enabled ? "On" : "Off", COLOR_BLACK);

    gfx_draw_string(gfx, x + 12, y + ROW_ACCENT_Y, "Accent:", COLOR_BLACK);
    for (int i = 0; i < NUM_ACCENTS; i++) {
        int sx = x + 90 + i * 26;
        gfx_fill_rect(gfx, sx, y + ROW_ACCENT_Y - 4, 20, 20, accent_choices[i]);
        if (accent_choices[i] == g_accent_color) {
            gfx_draw_rect(gfx, sx - 2, y + ROW_ACCENT_Y - 6, 24, 24, COLOR_BLACK);
        }
    }

    gfx_draw_string(gfx, x + 12, y + ROW_THEME_Y, "Taskbar:", COLOR_BLACK);
    draw_toggle(gfx, x + 110, y + ROW_THEME_Y - 4, g_dark_theme);
    gfx_draw_string(gfx, x + 162, y + ROW_THEME_Y, g_dark_theme ? "Dark" : "Light", COLOR_BLACK);

    gfx_draw_string(gfx, x + 12, y + ROW_BAR_Y, "Position:", COLOR_BLACK);
    gfx_draw_rect(gfx, x + 110, y + ROW_BAR_Y - 4, 60, 20, COLOR_BLACK);
    gfx_draw_string(gfx, x + 118, y + ROW_BAR_Y, "Bottom", COLOR_BLACK);
    gfx_draw_rect(gfx, x + 176, y + ROW_BAR_Y - 4, 44, 20, COLOR_BLACK);
    gfx_draw_string(gfx, x + 184, y + ROW_BAR_Y, "Top", COLOR_BLACK);
    gfx_fill_rect(gfx, x + (g_taskbar_top ? 176 : 110), y + ROW_BAR_Y + 16,
                  g_taskbar_top ? 44 : 60, 2, g_accent_color);

    char line[80]; int pos;

    pos = 0; append_str(line, &pos, 80, "System: ");
    append_str(line, &pos, 80, MINIOS_BUILD);
    gfx_draw_string(gfx, x + 12, y + ROW_INFO_Y, line, COLOR_BLACK);

    pos = 0; append_str(line, &pos, 80, "RAM detected: ");
    append_dec(line, &pos, 80, g_ram_total_mb);
    append_str(line, &pos, 80, " MB");
    gfx_draw_string(gfx, x + 12, y + ROW_INFO_Y + 18, line, 0x444444);

    pos = 0; append_str(line, &pos, 80, "Disk: ");
    append_str(line, &pos, 80, g_disk_present ? g_disk_model : "none");
    gfx_draw_string(gfx, x + 12, y + ROW_INFO_Y + 36, line, 0x444444);

    pos = 0; append_str(line, &pos, 80, "Disk size: ");
    append_dec(line, &pos, 80, g_disk_sectors / 2048);
    append_str(line, &pos, 80, " MB");
    gfx_draw_string(gfx, x + 12, y + ROW_INFO_Y + 54, line, 0x444444);

    pos = 0; append_str(line, &pos, 80, "File save to disk: ");
    append_str(line, &pos, 80, g_fs_disk_ready ? "active" : "no disk found");
    gfx_draw_string(gfx, x + 12, y + ROW_INFO_Y + 72, line,
                    g_fs_disk_ready ? 0x1A9E5C : 0xB05050);

    gfx_fill_rounded_rect(gfx, x + 12, y + ROW_SAVE_Y, 110, 22, 6, g_accent_color);
    gfx_draw_string(gfx, x + 26, y + ROW_SAVE_Y + 7, "Save settings", COLOR_BLACK);
    if (last_save_status == 1) {
        gfx_draw_string(gfx, x + 132, y + ROW_SAVE_Y + 7, "Saved to disk", 0x1A9E5C);
    } else if (last_save_status == -1) {
        gfx_draw_string(gfx, x + 132, y + ROW_SAVE_Y + 7, "Save failed", 0xB05050);
    }
}

int settings_handle_click(int mx, int my, int x, int y, int w, int h) {
    (void)w; (void)h;
    int rx = mx - x, ry = my - y;

    if (ry >= ROW_WALL_Y - 4 && ry <= ROW_WALL_Y + 14 && rx >= 110 && rx <= 154) {
        g_wallpaper_enabled = !g_wallpaper_enabled; return 1;
    }
    if (ry >= ROW_ACCENT_Y - 4 && ry <= ROW_ACCENT_Y + 16) {
        for (int i = 0; i < NUM_ACCENTS; i++) {
            int sx = 90 + i * 26;
            if (rx >= sx && rx <= sx + 20) { g_accent_color = accent_choices[i]; return 1; }
        }
    }
    if (ry >= ROW_THEME_Y - 4 && ry <= ROW_THEME_Y + 14 && rx >= 110 && rx <= 154) {
        g_dark_theme = !g_dark_theme; return 1;
    }
    if (ry >= ROW_BAR_Y - 4 && ry <= ROW_BAR_Y + 16) {
        if (rx >= 110 && rx <= 170) { g_taskbar_top = 0; return 1; }
        if (rx >= 176 && rx <= 220) { g_taskbar_top = 1; return 1; }
    }
    if (ry >= ROW_SAVE_Y && ry <= ROW_SAVE_Y + 22 && rx >= 12 && rx <= 122) {
        settings_save(); return 1;
    }
    return 0;
}
