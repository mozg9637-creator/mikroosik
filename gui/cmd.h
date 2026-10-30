#ifndef GUI_CMD_H
#define GUI_CMD_H

#include "wm.h"
#include "../drivers/gfx.h"

// Оконное приложение "CMD" - терминал с полным доступом к системе, поверх
// того же обработчика команд (kernel/console_cmd.h), что использует
// полноэкранный DOS-режим и экран восстановления после сбоя.

void cmd_window_init(window_t* win);
// Печатает приглашение и выполняет команду так, будто её ввели руками.
void cmd_run_command(window_t* win, const char* command);
void cmd_handle_key(window_t* win, char c);
void cmd_render(window_t* win, gfx_context_t* gfx, int x, int y, int w, int h, int is_active);

#endif
