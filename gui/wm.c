#include "wm.h"
#include "calc.h"
#include "../kernel/vfs.h"
#include "../kernel/pe.h"
#include "../kernel/fs.h"
#include "installer.h"
#include "settings.h"
#include "game.h"
#include "cmd.h"
#include <stddef.h>

static void k_strcpy(char* dst, const char* src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static int str_ends_with(const char* str, const char* suffix) {
    int str_len = 0, suf_len = 0;
    while (str[str_len]) str_len++;
    while (suffix[suf_len]) suf_len++;
    if (suf_len > str_len) return 0;
    for (int i = 0; i < suf_len; i++) {
        if (str[str_len - suf_len + i] != suffix[i]) return 0;
    }
    return 1;
}

static void append_str(char* dst, int* pos, int max, const char* src) {
    while (*src && *pos < max - 1) { dst[(*pos)++] = *src++; }
    dst[*pos] = 0;
}

static void append_hex(char* dst, int* pos, int max, uint32_t val) {
    char hexbuf[9];
    const char* digits = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        hexbuf[7 - i] = digits[(val >> (i * 4)) & 0xF];
    }
    hexbuf[8] = 0;
    append_str(dst, pos, max, "0x");
    append_str(dst, pos, max, hexbuf);
}

static void append_dec(char* dst, int* pos, int max, uint32_t val) {
    char buf[12];
    int i = 11;
    buf[i--] = 0;
    if (val == 0) buf[i--] = '0';
    while (val > 0 && i >= 0) {
        buf[i--] = '0' + (val % 10);
        val /= 10;
    }
    append_str(dst, pos, max, &buf[i + 1]);
}

static installer_state_t installer_instances[MAX_WINDOWS];
static game_state_t game_instances[MAX_WINDOWS];
#define NOTEPAD_SAVE_NAME "notepad.txt"

void wm_init(wm_state_t* wm) {
    wm->window_count = 0;
    wm->dragging_window = -1;
    wm->active_window = -1;
    for (int i = 0; i < MAX_WINDOWS; i++) wm->windows[i].visible = 0;
}

int wm_create_window(wm_state_t* wm, int x, int y, int w, int h, const char* title, window_type_t type) {
    if (wm->window_count >= MAX_WINDOWS) return -1;
    int idx = wm->window_count++;
    window_t* win = &wm->windows[idx];
    win->x = x; win->y = y; win->w = w; win->h = h;
    k_strcpy(win->title, title, 64);
    win->visible = 1;
    win->is_dragging = 0;
    win->type = type;
    win->text[0] = 0;
    win->text_len = 0;
    win->cursor_visible_timer = 0;
    win->save_flash_timer = 0;
    win->fm_dir = 0;
    win->show_popup = 0;
    win->popup_text[0] = 0;
    win->cmd_input[0] = 0;
    win->cmd_input_len = 0;

    win->installer_state = NULL;
    win->game_state = NULL;

    if (type == WIN_TYPE_CMD) {
        cmd_window_init(win);
    } else if (type == WIN_TYPE_INSTALLER) {
        installer_init(&installer_instances[idx]);
        win->installer_state = &installer_instances[idx];
    } else if (type == WIN_TYPE_GAME) {
        game_init(&game_instances[idx]);
        win->game_state = &game_instances[idx];
    } else if (type == WIN_TYPE_NOTEPAD) {
        // Реальная загрузка с диска: если раньше уже сохраняли Notepad,
        // восстанавливаем текст автоматически при открытии окна.
        int loaded = fs_load(NOTEPAD_SAVE_NAME, win->text, NOTEPAD_TEXT_MAX);
        win->text_len = loaded > 0 ? loaded : 0;
        if (loaded <= 0) win->text[0] = 0;
    }

    wm->active_window = idx;
    return idx;
}

void wm_close_window(wm_state_t* wm, int index) {
    if (index < 0 || index >= wm->window_count) return;
    wm->windows[index].visible = 0;
    if (wm->active_window == index) wm->active_window = -1;
}

static int point_in_rect(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

static void wm_raise_window(wm_state_t* wm, int idx) {
    if (idx < 0 || idx >= wm->window_count - 1) {
        if (idx >= 0) wm->active_window = idx;
        return;
    }
    window_t moved = wm->windows[idx];

    // Перемещаем связанные installer_instances/game_instances вместе с окнами,
    // чтобы указатели каждого окна остались верными после сдвига.
    installer_state_t moved_inst = installer_instances[idx];
    game_state_t moved_game = game_instances[idx];

    for (int i = idx; i < wm->window_count - 1; i++) {
        wm->windows[i] = wm->windows[i + 1];
        installer_instances[i] = installer_instances[i + 1];
        game_instances[i] = game_instances[i + 1];
        if (wm->windows[i].type == WIN_TYPE_INSTALLER) {
            wm->windows[i].installer_state = &installer_instances[i];
        } else if (wm->windows[i].type == WIN_TYPE_GAME) {
            wm->windows[i].game_state = &game_instances[i];
        }
    }
    wm->windows[wm->window_count - 1] = moved;
    installer_instances[wm->window_count - 1] = moved_inst;
    game_instances[wm->window_count - 1] = moved_game;
    if (wm->windows[wm->window_count - 1].type == WIN_TYPE_INSTALLER) {
        wm->windows[wm->window_count - 1].installer_state = &installer_instances[wm->window_count - 1];
    } else if (wm->windows[wm->window_count - 1].type == WIN_TYPE_GAME) {
        wm->windows[wm->window_count - 1].game_state = &game_instances[wm->window_count - 1];
    }
    wm->active_window = wm->window_count - 1;
}

void wm_focus_window(wm_state_t* wm, int index) {
    wm_raise_window(wm, index);
}

void wm_handle_mouse(wm_state_t* wm, mouse_state_t* mouse) {
    if (wm->dragging_window != -1) {
        if (!mouse->left_button) {
            wm->dragging_window = -1;
        } else {
            window_t* win = &wm->windows[wm->dragging_window];
            win->x = mouse->x - wm->drag_offset_x;
            win->y = mouse->y - wm->drag_offset_y;
            if (win->x < 0) win->x = 0;
            if (win->y < 0) win->y = 0;
        }
        return;
    }

    static int prev_left_button = 0;
    int click_started = mouse->left_button && !prev_left_button;
    prev_left_button = mouse->left_button;

    if (!click_started) return;

    for (int i = wm->window_count - 1; i >= 0; i--) {
        window_t* win = &wm->windows[i];
        if (!win->visible) continue;
        if (!point_in_rect(mouse->x, mouse->y, win->x, win->y, win->w, win->h)) continue;

        int close_x = win->x + win->w - CLOSE_BTN_SIZE - 4;
        int close_y = win->y + (TITLEBAR_HEIGHT - CLOSE_BTN_SIZE) / 2;
        if (point_in_rect(mouse->x, mouse->y, close_x, close_y, CLOSE_BTN_SIZE, CLOSE_BTN_SIZE)) {
            wm_close_window(wm, i);
            return;
        }

        if (win->type == WIN_TYPE_NOTEPAD) {
            int save_x = close_x - SAVE_BTN_SIZE - 6;
            int save_y = win->y + (TITLEBAR_HEIGHT - SAVE_BTN_SIZE) / 2;
            if (point_in_rect(mouse->x, mouse->y, save_x, save_y, SAVE_BTN_SIZE, SAVE_BTN_SIZE)) {
                // Реальное сохранение содержимого Notepad на диск через ATA.
                if (fs_save(NOTEPAD_SAVE_NAME, win->text, win->text_len)) {
                    win->save_flash_timer = 30;
                }
                wm_raise_window(wm, i);
                return;
            }
        }

        if (win->type == WIN_TYPE_CALC) {
            if (calc_handle_click(mouse->x, mouse->y, win->x, win->y, win->w, win->h)) {
                wm_raise_window(wm, i);
                return;
            }
        }
        if (win->type == WIN_TYPE_SETTINGS) {
            if (settings_handle_click(mouse->x, mouse->y, win->x, win->y, win->w, win->h)) {
                wm_raise_window(wm, i);
                return;
            }
        }

        if (point_in_rect(mouse->x, mouse->y, win->x, win->y, win->w, TITLEBAR_HEIGHT)) {
            int offset_x = mouse->x - win->x;
            int offset_y = mouse->y - win->y;
            wm_raise_window(wm, i);
            wm->dragging_window = wm->window_count - 1;
            wm->drag_offset_x = offset_x;
            wm->drag_offset_y = offset_y;
            return;
        }

        if (win->type == WIN_TYPE_INSTALLER) {
            installer_handle_click((installer_state_t*)win->installer_state,
                mouse->x, mouse->y, win->x, win->y, win->w, win->h);
            wm_raise_window(wm, i);
            return;
        }

        if (win->type == WIN_TYPE_FILEMANAGER) {
            if (win->show_popup) {
                win->show_popup = 0;
                wm_raise_window(wm, i);
                return;
            }

            int list_y = win->y + TITLEBAR_HEIGHT + 8 + 14;
            int row_h = 18;
            if (mouse->y >= list_y) {
                int row = (mouse->y - list_y) / row_h;
                int cursor_row = 0;

                if (win->fm_dir != 0) {
                    if (row == 0) {
                        win->fm_dir = vfs_parent(win->fm_dir);
                        wm_raise_window(wm, i);
                        return;
                    }
                    cursor_row = 1;
                }

                int children[32];
                int count = vfs_get_children(win->fm_dir, children, 32);
                int list_index = row - cursor_row;
                if (list_index >= 0 && list_index < count) {
                    int idx = children[list_index];
                    if (vfs_is_dir(idx)) {
                        win->fm_dir = idx;
                    } else if (str_ends_with(vfs_name(idx), ".bbbd")) {
                        char cmdline[64];
                        int cp = 0;
                        append_str(cmdline, &cp, 64, "run ");
                        append_str(cmdline, &cp, 64, vfs_name(idx));
                        int ni = wm_create_window(wm, 170, 120, 480, 320, vfs_name(idx), WIN_TYPE_CMD);
                        if (ni >= 0) {
                            cmd_run_command(&wm->windows[ni], cmdline);
                            wm->active_window = ni;
                        }
                        return;
                    } else if (str_ends_with(vfs_name(idx), ".exe")) {
                        uint32_t demo_size;
                        const uint8_t* demo = pe_get_demo_exe(&demo_size);
                        pe_info_t info;
                        pe_parse(demo, demo_size, &info);

                        int pos = 0;
                        append_str(win->popup_text, &pos, 256, "PE header demo parse:\n");
                        append_str(win->popup_text, &pos, 256, "Arch: ");
                        append_str(win->popup_text, &pos, 256, pe_machine_name(info.machine));
                        append_str(win->popup_text, &pos, 256, "\nSections: ");
                        append_dec(win->popup_text, &pos, 256, info.num_sections);
                        append_str(win->popup_text, &pos, 256, "\nEntry: ");
                        append_hex(win->popup_text, &pos, 256, info.entry_point);
                        append_str(win->popup_text, &pos, 256, "\nBase: ");
                        append_hex(win->popup_text, &pos, 256, info.image_base);
                        append_str(win->popup_text, &pos, 256, "\nReal exe files need a\ndisk driver - next step");

                        win->show_popup = 1;
                    }
                }
                wm_raise_window(wm, i);
                return;
            }
        }

        wm_raise_window(wm, i);
        return;
    }
}

void wm_update_games(wm_state_t* wm, mouse_state_t* mouse) {
    for (int i = 0; i < wm->window_count; i++) {
        window_t* win = &wm->windows[i];
        if (!win->visible || win->type != WIN_TYPE_GAME || !win->game_state) continue;
        game_update((game_state_t*)win->game_state, mouse, win->x, win->y, win->w, win->h);
    }
}

void wm_handle_key(wm_state_t* wm, char c) {
    if (wm->active_window < 0 || wm->active_window >= wm->window_count) return;
    window_t* win = &wm->windows[wm->active_window];
    if (!win->visible) return;

    if (win->type == WIN_TYPE_INSTALLER && win->installer_state) {
        installer_handle_key((installer_state_t*)win->installer_state, c);
        return;
    }

    if (win->type == WIN_TYPE_CALC) {
        calc_handle_key(c);
        return;
    }
    if (win->type == WIN_TYPE_CMD) {
        cmd_handle_key(win, c);
        return;
    }

    if (win->type != WIN_TYPE_NOTEPAD) return;

    if (c == '\b') {
        if (win->text_len > 0) {
            win->text_len--;
            win->text[win->text_len] = 0;
        }
    } else if (c >= 32 && c < 127) {
        if (win->text_len < NOTEPAD_TEXT_MAX - 1) {
            win->text[win->text_len++] = c;
            win->text[win->text_len] = 0;
        }
    } else if (c == '\n') {
        if (win->text_len < NOTEPAD_TEXT_MAX - 1) {
            win->text[win->text_len++] = '\n';
            win->text[win->text_len] = 0;
        }
    }
}

static void draw_close_button(gfx_context_t* gfx, int x, int y) {
    for (int i = 0; i < CLOSE_BTN_SIZE; i++) {
        gfx_put_pixel(gfx, x + i, y + i, COLOR_WHITE);
        gfx_put_pixel(gfx, x + i, y + i + 1, COLOR_WHITE);
        gfx_put_pixel(gfx, x + CLOSE_BTN_SIZE - 1 - i, y + i, COLOR_WHITE);
        gfx_put_pixel(gfx, x + CLOSE_BTN_SIZE - 1 - i, y + i + 1, COLOR_WHITE);
    }
}

void wm_render(wm_state_t* wm, gfx_context_t* gfx) {
    for (int i = 0; i < wm->window_count; i++) {
        window_t* win = &wm->windows[i];
        if (!win->visible) continue;

        int is_active = (i == wm->active_window);

        gfx_fill_rect(gfx, win->x, win->y + TITLEBAR_HEIGHT, win->w, win->h - TITLEBAR_HEIGHT, COLOR_WINDOW_BG);

        // Яркий градиентный заголовок вместо плоской заливки - активное окно
        // ещё и использует акцентный цвет, выбранный в Settings.
        if (is_active) {
            gfx_fill_gradient_v(gfx, win->x, win->y, win->w, TITLEBAR_HEIGHT, g_accent_color, COLOR_TITLEBAR2);
        } else {
            gfx_fill_gradient_v(gfx, win->x, win->y, win->w, TITLEBAR_HEIGHT, 0x5A6B80, 0x475466);
        }
        gfx_draw_string(gfx, win->x + 6, win->y + 8, win->title, COLOR_TITLETEXT);

        int close_x = win->x + win->w - CLOSE_BTN_SIZE - 4;
        int close_y = win->y + (TITLEBAR_HEIGHT - CLOSE_BTN_SIZE) / 2;
        draw_close_button(gfx, close_x, close_y);

        if (win->type == WIN_TYPE_NOTEPAD) {
            int save_x = close_x - SAVE_BTN_SIZE - 6;
            int save_y = win->y + (TITLEBAR_HEIGHT - SAVE_BTN_SIZE) / 2;
            uint32_t save_color = win->save_flash_timer > 0 ? COLOR_ACCENT : 0xFFFFFF;
            gfx_fill_rounded_rect(gfx, save_x, save_y, SAVE_BTN_SIZE, SAVE_BTN_SIZE, 3, save_color);
            gfx_fill_rect(gfx, save_x + 3, save_y + 3, SAVE_BTN_SIZE - 10, 4, 0x2E86FF);
            if (win->save_flash_timer > 0) win->save_flash_timer--;
        }

        gfx_draw_rect(gfx, win->x, win->y, win->w, win->h, COLOR_BORDER);

        if (win->type == WIN_TYPE_NOTEPAD) {
            int text_x = win->x + 8;
            int text_y = win->y + TITLEBAR_HEIGHT + 8;
            int max_width = win->w - 16;
            int chars_per_line = max_width / 8;
            if (chars_per_line < 1) chars_per_line = 1;

            int cx = 0;
            int line_y = text_y;
            for (int k = 0; k < win->text_len; k++) {
                char c = win->text[k];
                if (c == '\n' || cx >= chars_per_line) {
                    line_y += 10;
                    cx = 0;
                    if (c == '\n') continue;
                }
                gfx_draw_char(gfx, text_x + cx * 8, line_y, c, COLOR_BLACK);
                cx++;
            }

            if (is_active) {
                win->cursor_visible_timer++;
                if ((win->cursor_visible_timer / 15) % 2 == 0) {
                    gfx_fill_rect(gfx, text_x + cx * 8, line_y, 2, 8, COLOR_BLACK);
                }
            }
        } else if (win->type == WIN_TYPE_FILEMANAGER) {
            int list_x = win->x + 8;
            int list_y = win->y + TITLEBAR_HEIGHT + 8;

            gfx_draw_string(gfx, list_x, list_y - 6, vfs_name(win->fm_dir), 0x555555);

            int row_h = 18;
            int y_off = list_y + 14;

            if (win->fm_dir != 0) {
                gfx_draw_string(gfx, list_x, y_off, "[..]", 0x0A6CC4);
                y_off += row_h;
            }

            int children[32];
            int count = vfs_get_children(win->fm_dir, children, 32);
            for (int k = 0; k < count; k++) {
                int idx = children[k];
                if (vfs_is_dir(idx)) {
                    gfx_draw_string(gfx, list_x, y_off, "[DIR]", 0x0A6CC4);
                    gfx_draw_string(gfx, list_x + 48, y_off, vfs_name(idx), COLOR_BLACK);
                } else {
                    gfx_draw_string(gfx, list_x, y_off, vfs_name(idx), COLOR_BLACK);
                }
                y_off += row_h;
            }

            if (win->show_popup) {
                int px = win->x + 30, py = win->y + 50, pw = win->w - 60, ph = 140;
                gfx_fill_rect(gfx, px, py, pw, ph, 0xFFF8DC);
                gfx_draw_rect(gfx, px, py, pw, ph, COLOR_BORDER);
                gfx_draw_string(gfx, px + 8, py + 8, win->popup_text, COLOR_BLACK);
            }
        } else if (win->type == WIN_TYPE_INSTALLER) {
            installer_state_t* inst = (installer_state_t*)win->installer_state;
            if (inst->step == INSTALL_STEP_PROGRESS) {
                inst->progress_timer++;
                if (inst->progress_timer > 3) {
                    inst->progress_timer = 0;
                    // Каждый тик - ОДИН настоящий шаг self-install (запись
                    // + чтение-проверка одного сектора на реальный диск).
                    int r = installer_write_next_sector(inst);
                    if (r < 0) {
                        inst->step = INSTALL_STEP_FAILED;
                    } else if (r == 0) {
                        inst->step = INSTALL_STEP_DONE;
                    }
                }
            }
            installer_render(inst, gfx, win->x, win->y, win->w, win->h);
        } else if (win->type == WIN_TYPE_SETTINGS) {
            settings_render(gfx, win->x, win->y, win->w, win->h);
        } else if (win->type == WIN_TYPE_GAME && win->game_state) {
            game_render((game_state_t*)win->game_state, gfx, win->x, win->y, win->w, win->h);
        } else if (win->type == WIN_TYPE_CALC) {
            calc_render(gfx, win->x, win->y, win->w, win->h);
        } else if (win->type == WIN_TYPE_CMD) {
            cmd_render(win, gfx,
                       win->x, win->y + TITLEBAR_HEIGHT, win->w, win->h - TITLEBAR_HEIGHT,
                       is_active);
        }
    }
}
