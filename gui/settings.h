#ifndef SETTINGS_H
#define SETTINGS_H
#include "../drivers/gfx.h"
#include <stdint.h>

extern int      g_wallpaper_enabled;
extern uint32_t g_accent_color;
extern int      g_dark_theme;
extern int      g_taskbar_top;

extern uint32_t g_ram_total_mb;
extern int      g_disk_present;
extern uint32_t g_disk_sectors;
extern char     g_disk_model[41];
extern int      g_fs_disk_ready;

void settings_render(gfx_context_t* gfx, int x, int y, int w, int h);
int  settings_handle_click(int mx, int my, int x, int y, int w, int h);
int  settings_save(void);
int  settings_load(void);

#endif
