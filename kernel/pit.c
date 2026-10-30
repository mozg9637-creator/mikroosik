#include "pit.h"
#include "io.h"
#include "idt.h"

static volatile uint32_t tick_count = 0;

static void pit_irq_handler(void) {
    tick_count++;
}

// Стабильный "метроном" кадров — без него главный цикл рисует настолько
// неравномерно, что движение мыши визуально дёргается.
void pit_init(uint32_t frequency) {
    uint32_t divisor = 1193182 / frequency;
    outb(0x43, 0x36);
    outb(0x40, divisor & 0xFF);
    outb(0x40, (divisor >> 8) & 0xFF);
    irq_install_handler(0, pit_irq_handler);
}

uint32_t pit_get_ticks(void) {
    return tick_count;
}

void pit_wait_ticks(uint32_t ticks) {
    uint32_t target = tick_count + ticks;
    while (tick_count < target) {
        __asm__ volatile ("hlt");
    }
}
