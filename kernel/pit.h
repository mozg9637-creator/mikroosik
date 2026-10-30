#ifndef PIT_H
#define PIT_H
#include <stdint.h>
void pit_init(uint32_t frequency);
uint32_t pit_get_ticks(void);
void pit_wait_ticks(uint32_t ticks);
#endif
