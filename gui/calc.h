#ifndef CALC_H
#define CALC_H

#include "../drivers/gfx.h"
#include <stdint.h>

void calc_render(gfx_context_t* gfx, int x, int y, int w, int h);
int  calc_handle_click(int mx, int my, int x, int y, int w, int h);
void calc_handle_key(char c);

#endif
