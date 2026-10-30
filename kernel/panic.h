#ifndef PANIC_H
#define PANIC_H

#include "../drivers/gfx.h"

void panic_init(gfx_context_t* gfx);
void isr_handler_dispatch(uint32_t int_num, uint32_t error_code) __attribute__((noreturn));
void panic_meme_crash(void) __attribute__((noreturn));

#endif
