#include "cmd.h"
#include "../kernel/console_cmd.h"
#include <stddef.h>

#define CMD_PROMPT "C:\\MINIOS> "

// Печатает текст в прокручиваемую историю окна (win->text). Когда буфер
// заполняется, сдвигаем его на четверть влево, чтобы старый вывод плавно
// "уезжал" наверх, а не обрезался разом.
static void cmd_print(void* ctx, const char* s) {
    window_t* win = (window_t*)ctx;
    int len = 0;
    while (s[len]) len++;

    if (win->text_len + len >= NOTEPAD_TEXT_MAX - 1) {
        int shift = NOTEPAD_TEXT_MAX / 4;
        if (shift > win->text_len) shift = win->text_len;
        for (int i = shift; i < win->text_len; i++) win->text[i - shift] = win->text[i];
        win->text_len -= shift;
    }

    for (int i = 0; i < len && win->text_len < NOTEPAD_TEXT_MAX - 1; i++) {
        win->text[win->text_len++] = s[i];
    }
    win->text[win->text_len] = 0;
}

void cmd_window_init(window_t* win) {
    win->text[0] = 0;
    win->text_len = 0;
    win->cmd_input[0] = 0;
    win->cmd_input_len = 0;

    cmd_print(win, "MiniOS Command Prompt - full system access, no restrictions.\n");
    cmd_print(win, "Type 'help' for a list of commands.\n\n");
}

void cmd_run_command(window_t* win, const char* command) {
    cmd_print(win, CMD_PROMPT);
    cmd_print(win, command);
    cmd_print(win, "\n");
    console_cmd_execute(command, cmd_print, win);
    cmd_print(win, "\n");
}

void cmd_handle_key(window_t* win, char c) {
    if (c == '\b') {
        if (win->cmd_input_len > 0) {
            win->cmd_input_len--;
            win->cmd_input[win->cmd_input_len] = 0;
        }
    } else if (c == '\n') {
        cmd_print(win, CMD_PROMPT);
        cmd_print(win, win->cmd_input);
        cmd_print(win, "\n");

        int result = console_cmd_execute(win->cmd_input, cmd_print, win);
        if (result == CONSOLE_CMD_CLEAR) {
            win->text[0] = 0;
            win->text_len = 0;
        } else {
            cmd_print(win, "\n");
        }

        win->cmd_input[0] = 0;
        win->cmd_input_len = 0;
    } else if (c >= 32 && c < 127) {
        if (win->cmd_input_len < CMD_INPUT_MAX - 1) {
            win->cmd_input[win->cmd_input_len++] = c;
            win->cmd_input[win->cmd_input_len] = 0;
        }
    }
}

void cmd_render(window_t* win, gfx_context_t* gfx, int x, int y, int w, int h, int is_active) {
    (void)h;
    gfx_fill_rect(gfx, x, y, w, h, COLOR_TERM_BG);

    int max_width = w - 16;
    int chars_per_line = max_width / 8;
    if (chars_per_line < 1) chars_per_line = 1;

    int text_x = x + 8;
    int line_y = y + 8;
    int cx = 0;

    for (int k = 0; k < win->text_len; k++) {
        char c = win->text[k];
        if (c == '\n' || cx >= chars_per_line) {
            line_y += 10;
            cx = 0;
            if (c == '\n') continue;
        }
        gfx_draw_char(gfx, text_x + cx * 8, line_y, c, COLOR_TERM_FG);
        cx++;
    }

    const char* prompt = CMD_PROMPT;
    for (int p = 0; prompt[p]; p++) {
        if (cx >= chars_per_line) { line_y += 10; cx = 0; }
        gfx_draw_char(gfx, text_x + cx * 8, line_y, prompt[p], COLOR_TERM_FG);
        cx++;
    }
    for (int k = 0; k < win->cmd_input_len; k++) {
        if (cx >= chars_per_line) { line_y += 10; cx = 0; }
        gfx_draw_char(gfx, text_x + cx * 8, line_y, win->cmd_input[k], COLOR_TERM_FG);
        cx++;
    }

    if (is_active) {
        win->cursor_visible_timer++;
        if ((win->cursor_visible_timer / 15) % 2 == 0) {
            gfx_fill_rect(gfx, text_x + cx * 8, line_y, 2, 8, COLOR_TERM_FG);
        }
    }
}
