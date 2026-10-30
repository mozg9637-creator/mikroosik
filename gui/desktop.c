#include "desktop.h"
#include "settings.h"
#include "../assets/wallpaper_data.h"
#include "../assets/wallpaper_off_data.h"
#include "../assets/icon_folder.h"
#include "../assets/icon_notepad.h"
#include "../assets/icon_settings.h"

void desktop_draw_wallpaper(gfx_context_t* gfx) {
    if (g_wallpaper_enabled) {
        gfx_draw_bitmap_scaled(gfx, 0, 0, gfx->width, gfx->height,
                                wallpaper_pixels, WALLPAPER_PIXELS_W, WALLPAPER_PIXELS_H_PX);
        // Лёгкое затемнение снизу для читаемости иконок/текста поверх фото
        gfx_fill_rect(gfx, 0, 0, gfx->width, 26, 0x000000);
    } else {
        // Раньше при "Wallpaper: Off" рисовался плоский градиент. По просьбе
        // пользователя теперь и в этом режиме показывается картинка - его
        // собственные обои "Work Hard Dream Big" - вместо пустого фона.
        gfx_draw_bitmap_scaled(gfx, 0, 0, gfx->width, gfx->height,
                                wallpaper_off_pixels, WALLPAPER_OFF_PIXELS_W, WALLPAPER_OFF_PIXELS_H_PX);
    }
}

void desktop_init(desktop_state_t* desktop) {
    desktop->icon_count = 0;
    desktop->last_clicked_icon = -1;

    if (desktop->icon_count < MAX_DESKTOP_ICONS) {
        desktop->icons[desktop->icon_count].x = 20;
        desktop->icons[desktop->icon_count].y = 20;
        desktop->icons[desktop->icon_count].label = "Notepad";
        desktop->icons[desktop->icon_count].type = ICON_NOTEPAD;
        desktop->icons[desktop->icon_count].double_click_timer = 0;
        desktop->icon_count++;
    }

    if (desktop->icon_count < MAX_DESKTOP_ICONS) {
        desktop->icons[desktop->icon_count].x = 20;
        desktop->icons[desktop->icon_count].y = 20 + ICON_SIZE + ICON_LABEL_HEIGHT + 20;
        desktop->icons[desktop->icon_count].label = "Files";
        desktop->icons[desktop->icon_count].type = ICON_FILE_MANAGER;
        desktop->icons[desktop->icon_count].double_click_timer = 0;
        desktop->icon_count++;
    }

    if (desktop->icon_count < MAX_DESKTOP_ICONS) {
        desktop->icons[desktop->icon_count].x = 20;
        desktop->icons[desktop->icon_count].y = 20 + 2 * (ICON_SIZE + ICON_LABEL_HEIGHT + 20);
        desktop->icons[desktop->icon_count].label = "Settings";
        desktop->icons[desktop->icon_count].type = ICON_SETTINGS;
        desktop->icons[desktop->icon_count].double_click_timer = 0;
        desktop->icon_count++;
    }

    if (desktop->icon_count < MAX_DESKTOP_ICONS) {
        desktop->icons[desktop->icon_count].x = 20;
        desktop->icons[desktop->icon_count].y = 20 + 3 * (ICON_SIZE + ICON_LABEL_HEIGHT + 20);
        desktop->icons[desktop->icon_count].label = "Pong";
        desktop->icons[desktop->icon_count].type = ICON_GAME;
        desktop->icons[desktop->icon_count].double_click_timer = 0;
        desktop->icon_count++;
    }

    if (desktop->icon_count < MAX_DESKTOP_ICONS) {
        desktop->icons[desktop->icon_count].x = 20;
        desktop->icons[desktop->icon_count].y = 20 + 4 * (ICON_SIZE + ICON_LABEL_HEIGHT + 20);
        desktop->icons[desktop->icon_count].label = "CMD";
        desktop->icons[desktop->icon_count].type = ICON_CMD;
        desktop->icons[desktop->icon_count].double_click_timer = 0;
        desktop->icon_count++;
    }
}

static void draw_game_icon(gfx_context_t* gfx, int x, int y) {
    gfx_fill_gradient_v(gfx, x, y, ICON_SIZE, ICON_SIZE, 0x8A4DFF, 0x2E86FF);
    gfx_fill_rect(gfx, x + 8, y + 10, 4, 16, COLOR_WHITE);
    gfx_fill_rect(gfx, x + ICON_SIZE - 12, y + 10, 4, 16, COLOR_WHITE);
    gfx_fill_rect(gfx, x + ICON_SIZE / 2 - 3, y + ICON_SIZE / 2 - 3, 6, 6, COLOR_ACCENT);
}

static void draw_cmd_icon(gfx_context_t* gfx, int x, int y) {
    gfx_fill_rect(gfx, x, y, ICON_SIZE, ICON_SIZE, COLOR_TERM_BG);
    gfx_draw_string(gfx, x + 6, y + ICON_SIZE / 2 - 4, ">_", COLOR_TERM_FG);
}

static void draw_icon(gfx_context_t* gfx, int x, int y, const char* label, icon_type_t type) {
    // Мягкая тень + скруглённая плашка под иконкой - для "объёмного" вида
    gfx_fill_rounded_rect(gfx, x - 6, y - 6, ICON_SIZE + 12, ICON_SIZE + 12, 10, 0x14202D);

    switch (type) {
        case ICON_NOTEPAD:
            gfx_draw_bitmap_scaled(gfx, x, y, ICON_SIZE, ICON_SIZE,
                icon_notepad_pixels, ICON_NOTEPAD_PIXELS_W, ICON_NOTEPAD_PIXELS_H_PX);
            break;
        case ICON_FILE_MANAGER:
            gfx_draw_bitmap_scaled(gfx, x, y, ICON_SIZE, ICON_SIZE,
                icon_folder_pixels, ICON_FOLDER_PIXELS_W, ICON_FOLDER_PIXELS_H_PX);
            break;
        case ICON_SETTINGS:
            gfx_draw_bitmap_scaled(gfx, x, y, ICON_SIZE, ICON_SIZE,
                icon_settings_pixels, ICON_SETTINGS_PIXELS_W, ICON_SETTINGS_PIXELS_H_PX);
            break;
        case ICON_GAME:
            draw_game_icon(gfx, x, y);
            break;
        case ICON_CMD:
            draw_cmd_icon(gfx, x, y);
            break;
    }

    int text_width = 0;
    while (label[text_width]) text_width++;
    text_width *= 8;
    int text_x = x + (ICON_SIZE - text_width) / 2;
    if (text_x < x) text_x = x;
    gfx_draw_string(gfx, text_x + 1, y + ICON_SIZE + 5, label, COLOR_BLACK);
    gfx_draw_string(gfx, text_x, y + ICON_SIZE + 4, label, COLOR_WHITE);
}

void desktop_render(desktop_state_t* desktop, gfx_context_t* gfx) {
    for (int i = 0; i < desktop->icon_count; i++) {
        desktop_icon_t* icon = &desktop->icons[i];
        draw_icon(gfx, icon->x, icon->y, icon->label, icon->type);
    }
}

static int point_in_icon(int px, int py, int x, int y) {
    return px >= x && px < x + ICON_SIZE && py >= y && py < y + ICON_SIZE;
}

void desktop_handle_mouse(desktop_state_t* desktop, mouse_state_t* mouse, wm_state_t* wm) {
    static int prev_left_button = 0;
    int click = mouse->left_button && !prev_left_button;
    prev_left_button = mouse->left_button;

    if (!click) return;

    for (int i = 0; i < desktop->icon_count; i++) {
        desktop_icon_t* icon = &desktop->icons[i];
        if (!point_in_icon(mouse->x, mouse->y, icon->x, icon->y)) continue;

        if (desktop->last_clicked_icon == i) {
            icon->double_click_timer = 0;
            desktop->last_clicked_icon = -1;

            if (icon->type == ICON_NOTEPAD) {
                wm_create_window(wm, 100, 100, 500, 400, "Notepad", WIN_TYPE_NOTEPAD);
            } else if (icon->type == ICON_FILE_MANAGER) {
                wm_create_window(wm, 200, 150, 400, 300, "File Manager", WIN_TYPE_FILEMANAGER);
            } else if (icon->type == ICON_SETTINGS) {
                wm_create_window(wm, 220, 120, 360, 300, "Settings", WIN_TYPE_SETTINGS);
            } else if (icon->type == ICON_GAME) {
                wm_create_window(wm, 180, 100, 420, 300, "Pong", WIN_TYPE_GAME);
            } else if (icon->type == ICON_CMD) {
                wm_create_window(wm, 160, 110, 480, 320, "CMD", WIN_TYPE_CMD);
            }
        } else {
            desktop->last_clicked_icon = i;
            icon->double_click_timer = 30;
        }
        return;
    }

    desktop->last_clicked_icon = -1;
}
