#ifndef TASKBAR_H
#define TASKBAR_H

#include "../drivers/gfx.h"
#include "../drivers/mouse.h"
#include "wm.h"

void taskbar_render(wm_state_t* wm, gfx_context_t* gfx);
int  taskbar_handle_mouse(mouse_state_t* mouse, wm_state_t* wm, gfx_context_t* gfx);
int  taskbar_handle_key(char c);

#endif
