#include "panic.h"
#include "console.h"
#include <stdint.h>
#include <stddef.h>

static gfx_context_t* g_panic_gfx = NULL;

void panic_init(gfx_context_t* gfx) {
    g_panic_gfx = gfx;
}

// Имена исключений x86 для векторов 0-31 (то, что Intel называет "faults/
// traps/aborts"). Некоторые векторы (9, 15, 20+) зарезервированы Intel -
// на практике сюда почти никогда не попадают, но название на экране
// не помешает.
static const char* exception_name(uint32_t n) {
    switch (n) {
        case 0:  return "DIVIDE_BY_ZERO";
        case 1:  return "DEBUG";
        case 2:  return "NON_MASKABLE_INTERRUPT";
        case 3:  return "BREAKPOINT";
        case 4:  return "OVERFLOW";
        case 5:  return "BOUND_RANGE_EXCEEDED";
        case 6:  return "INVALID_OPCODE";
        case 7:  return "DEVICE_NOT_AVAILABLE";
        case 8:  return "DOUBLE_FAULT";
        case 10: return "INVALID_TSS";
        case 11: return "SEGMENT_NOT_PRESENT";
        case 12: return "STACK_SEGMENT_FAULT";
        case 13: return "GENERAL_PROTECTION_FAULT";
        case 14: return "PAGE_FAULT";
        case 16: return "X87_FLOATING_POINT_ERROR";
        case 17: return "ALIGNMENT_CHECK";
        case 18: return "MACHINE_CHECK";
        case 19: return "SIMD_FLOATING_POINT_ERROR";
        default: return "UNKNOWN_EXCEPTION";
    }
}

static void append_str(char* dst, int* pos, int max, const char* src) {
    while (*src && *pos < max - 1) dst[(*pos)++] = *src++;
    dst[*pos] = 0;
}

static void append_hex(char* dst, int* pos, int max, uint32_t val) {
    char hexbuf[9];
    const char* digits = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) hexbuf[7 - i] = digits[(val >> (i * 4)) & 0xF];
    hexbuf[8] = 0;
    append_str(dst, pos, max, "0x");
    append_str(dst, pos, max, hexbuf);
}

void isr_handler_dispatch(uint32_t int_num, uint32_t error_code) {
    static char title[64];
    static char line1[64];

    int pos = 0;
    append_str(title, &pos, sizeof(title), "FAULT: ");
    append_str(title, &pos, sizeof(title), exception_name(int_num));

    pos = 0;
    append_str(line1, &pos, sizeof(line1), "Vector: ");
    append_hex(line1, &pos, sizeof(line1), int_num);
    append_str(line1, &pos, sizeof(line1), "   Error code: ");
    append_hex(line1, &pos, sizeof(line1), error_code);

    if (g_panic_gfx) {
        console_run_panic(g_panic_gfx, title, line1, NULL);
    }

    // Если по какой-то причине framebuffer ещё не готов (сбой случился на
    // самом раннем этапе загрузки, до gfx_init), безопасный запасной
    // вариант - просто остановить процессор вместо неопределённого поведения.
    for (;;) { __asm__ volatile ("cli; hlt"); }
}

void panic_meme_crash(void) {
    gfx_context_t* gfx = g_panic_gfx;
    if (gfx) {
        gfx_fill_rect(gfx, 0, 0, gfx->width, gfx->height, 0x0078D7);
        gfx_draw_string(gfx, 40, 60,  ":(", COLOR_WHITE);
        gfx_draw_string(gfx, 40, 110, "IMBA OS ran into a problem and has been halted.", COLOR_WHITE);
        gfx_draw_string(gfx, 40, 130, "Automatic restart is disabled. Hold the reset button.", COLOR_WHITE);
        gfx_draw_string(gfx, 40, 180, "Если вы это читайте то зумерский мемасик до вас дошел", COLOR_WHITE);
        gfx_draw_string(gfx, 40, 220, "Stop code: 0x67z1209GAZAN75", COLOR_WHITE);
        gfx_draw_string(gfx, 40, 260, "Input is disabled in this state.", COLOR_WHITE);
    }
    for (;;) { __asm__ volatile ("cli; hlt"); }
}
