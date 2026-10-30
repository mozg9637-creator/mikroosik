#ifndef CURSOR_H
#define CURSOR_H
#include "../drivers/gfx.h"

static inline void draw_cursor(gfx_context_t* gfx, int x, int y) {
    static const char shape[12][8] = {
        "X.......",
        "XX......",
        "X.X.....",
        "X..X....",
        "X...X...",
        "X....X..",
        "X.....X.",
        "X......X",
        "X.....XX",
        "X..XXX..",
        "X.X.....",
        "XX......",
    };
    for (int row = 0; row < 12; row++) {
        for (int col = 0; col < 8; col++) {
            if (shape[row][col] == 'X') {
                gfx_put_pixel(gfx, x + col, y + row, COLOR_CURSOR);
            }
        }
    }
}

#endif
