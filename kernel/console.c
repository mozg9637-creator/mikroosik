#include "console.h"
#include "console_cmd.h"
#include "../drivers/keyboard.h"
#include "pit.h"
#include <stddef.h>

#define CONSOLE_MAX_LINES 400
#define CONSOLE_LINE_MAX  110
#define CONSOLE_INPUT_MAX 100
#define CHAR_W 8
#define LINE_H 10

typedef struct {
    gfx_context_t* gfx;
    uint32_t bg, fg;
    const char* prompt;

    char lines[CONSOLE_MAX_LINES][CONSOLE_LINE_MAX];
    int line_count;

    char build[CONSOLE_LINE_MAX];
    int build_len;

    char input[CONSOLE_INPUT_MAX];
    int input_len;
} console_state_t;

static void console_push_line(console_state_t* cs, const char* text) {
    if (cs->line_count >= CONSOLE_MAX_LINES) {
        for (int i = 1; i < CONSOLE_MAX_LINES; i++) {
            int j = 0;
            while (cs->lines[i][j]) { cs->lines[i - 1][j] = cs->lines[i][j]; j++; }
            cs->lines[i - 1][j] = 0;
        }
        cs->line_count = CONSOLE_MAX_LINES - 1;
    }
    int j = 0;
    while (text[j] && j < CONSOLE_LINE_MAX - 1) { cs->lines[cs->line_count][j] = text[j]; j++; }
    cs->lines[cs->line_count][j] = 0;
    cs->line_count++;
}

// Печатает текст произвольной длины, разбивая по '\n' на отдельные строки
// прокрутки. Текст без завершающего '\n' копится в cs->build до следующего
// вызова - так работает console_cmd_execute, отдающий текст кусками.
static void console_print(void* ctx, const char* s) {
    console_state_t* cs = (console_state_t*)ctx;
    while (*s) {
        if (*s == '\n') {
            cs->build[cs->build_len] = 0;
            console_push_line(cs, cs->build);
            cs->build_len = 0;
        } else if (cs->build_len < CONSOLE_LINE_MAX - 1) {
            cs->build[cs->build_len++] = *s;
        }
        s++;
    }
}

static void console_render(console_state_t* cs, int cursor_on) {
    gfx_context_t* gfx = cs->gfx;
    gfx_fill_rect(gfx, 0, 0, gfx->width, gfx->height, cs->bg);

    int rows_visible = (int)(gfx->height - 2 * LINE_H) / LINE_H;
    if (rows_visible < 1) rows_visible = 1;

    int start = cs->line_count - rows_visible;
    if (start < 0) start = 0;

    int y = 6;
    for (int i = start; i < cs->line_count; i++) {
        gfx_draw_string(gfx, 6, y, cs->lines[i], cs->fg);
        y += LINE_H;
    }

    // Текущая строка ввода с приглашением.
    gfx_draw_string(gfx, 6, y, cs->prompt, cs->fg);
    int prompt_w = 0;
    while (cs->prompt[prompt_w]) prompt_w++;
    gfx_draw_string(gfx, 6 + prompt_w * CHAR_W, y, cs->input, cs->fg);

    if (cursor_on) {
        int cx = 6 + (prompt_w + cs->input_len) * CHAR_W;
        gfx_fill_rect(gfx, cx, y, CHAR_W, LINE_H - 2, cs->fg);
    }

    gfx_swap_buffers(gfx);
}

// Основной блокирующий цикл: рисует, читает клавиатуру, выполняет команды.
// Общий и для дружелюбного DOS-режима, и для экрана восстановления после
// сбоя - разница только в цветах/приглашении и в приветственных строках,
// которые передаёт вызывающая сторона.
static void console_loop(console_state_t* cs) __attribute__((noreturn));
static void console_loop(console_state_t* cs) {
    // Важно для экрана восстановления после сбоя (BSOD): исключение CPU
    // приходит через interrupt-gate (см. kernel/idt.c), которая аппаратно
    // гасит флаг IF на входе. Раз мы отсюда уже не возвращаемся обычным
    // iret'ом, нужно включить прерывания вручную - иначе IRQ1 клавиатуры
    // больше никогда не сработает и командная строка не примет ни одной
    // клавиши. В обычном DOS-режиме прерывания и так уже включены
    // (idt_init() делает sti при загрузке) - повторный sti здесь безвреден.
    __asm__ volatile ("sti");

    int blink_timer = 0;
    for (;;) {
        blink_timer++;
        int cursor_on = (blink_timer / 15) % 2 == 0;
        console_render(cs, cursor_on);

        char c;
        while ((c = keyboard_get_last_char()) != 0) {
            if (c == '\n') {
                cs->input[cs->input_len] = 0;

                char echoed[CONSOLE_INPUT_MAX + 8];
                int pos = 0;
                const char* p = cs->prompt;
                while (*p && pos < (int)sizeof(echoed) - 1) echoed[pos++] = *p++;
                const char* in = cs->input;
                while (*in && pos < (int)sizeof(echoed) - 1) echoed[pos++] = *in++;
                echoed[pos] = 0;
                console_push_line(cs, echoed);

                int result = console_cmd_execute(cs->input, console_print, cs);
                if (cs->build_len > 0) {
                    cs->build[cs->build_len] = 0;
                    console_push_line(cs, cs->build);
                    cs->build_len = 0;
                }
                if (result == CONSOLE_CMD_CLEAR) {
                    cs->line_count = 0;
                }

                cs->input_len = 0;
                cs->input[0] = 0;
            } else if (c == '\b') {
                if (cs->input_len > 0) cs->input[--cs->input_len] = 0;
            } else if (c >= 32 && c < 127) {
                if (cs->input_len < CONSOLE_INPUT_MAX - 1) {
                    cs->input[cs->input_len++] = c;
                    cs->input[cs->input_len] = 0;
                }
            }
        }

        pit_wait_ticks(1);
    }
}

static void console_init(console_state_t* cs, gfx_context_t* gfx, uint32_t bg, uint32_t fg, const char* prompt) {
    cs->gfx = gfx;
    cs->bg = bg;
    cs->fg = fg;
    cs->prompt = prompt;
    cs->line_count = 0;
    cs->build_len = 0;
    cs->input_len = 0;
    cs->input[0] = 0;
}

void console_run_dos_mode(gfx_context_t* gfx) {
    static console_state_t cs;
    console_init(&cs, gfx, COLOR_TERM_BG, COLOR_TERM_FG, "C:\\MINIOS>");

    console_push_line(&cs, "MiniOS - Command Line (DOS mode)");
    console_push_line(&cs, "Full, unrestricted system access - no GUI, no limits.");
    console_push_line(&cs, "Type 'help' for a list of commands.");
    console_push_line(&cs, "");

    console_loop(&cs);
}

void console_run_panic(gfx_context_t* gfx, const char* title, const char* line1, const char* line2) {
    static console_state_t cs;
    console_init(&cs, gfx, COLOR_BSOD_BG, COLOR_BSOD_FG, "RECOVERY>");

    console_push_line(&cs, ":( MiniOS ran into a problem and needs to restart.");
    console_push_line(&cs, "");
    console_push_line(&cs, title);
    if (line1) console_push_line(&cs, line1);
    if (line2) console_push_line(&cs, line2);
    console_push_line(&cs, "");
    console_push_line(&cs, "A recovery command line is available below - full system");
    console_push_line(&cs, "access, same as the normal MiniOS command prompt.");
    console_push_line(&cs, "Type 'reboot' to restart or 'shutdown' to power off.");
    console_push_line(&cs, "");

    console_loop(&cs);
}
