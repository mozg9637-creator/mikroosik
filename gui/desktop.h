#ifndef DESKTOP_H
#define DESKTOP_H

#include "../drivers/gfx.h"
#include "../drivers/mouse.h"
#include "wm.h"

#define MAX_DESKTOP_ICONS 8
void desktop_draw_wallpaper(gfx_context_t* gfx);
#define ICON_SIZE 48
#define ICON_LABEL_HEIGHT 12

typedef enum {
    ICON_NOTEPAD,
    ICON_FILE_MANAGER,
    ICON_SETTINGS,
    ICON_GAME,
    ICON_CMD
} icon_type_t;

typedef struct {
    int x, y;
    const char* label;
    icon_type_t type;
    int double_click_timer;
} desktop_icon_t;

typedef struct {
    desktop_icon_t icons[MAX_DESKTOP_ICONS];
    int icon_count;
    int last_clicked_icon;
} desktop_state_t;

void desktop_init(desktop_state_t* desktop);
void desktop_render(desktop_state_t* desktop, gfx_context_t* gfx);
void desktop_handle_mouse(desktop_state_t* desktop, mouse_state_t* mouse, wm_state_t* wm);

#endif
