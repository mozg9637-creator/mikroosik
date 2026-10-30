#include "sound.h"
#include "power.h"
#include "io.h"

// Известные "магические" порты ACPI-выключения, распознаваемые QEMU
// и разными версиями VirtualBox. На реальном железе может не сработать —
// тогда безопасный fallback: останавливаем процессор.
void power_shutdown(void) {
    snd_shutdown();
    outw(0x604, 0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);

    __asm__ volatile ("cli");
    for (;;) { __asm__ volatile ("hlt"); }
}

// Перезагрузка через контроллер клавиатуры (порт 0x64, команда 0xFE) -
// работает в QEMU/VirtualBox и на большинстве реального железа. Если по
// какой-то причине это не сработало, запасной план - загрузить заведомо
// невалидный IDT и вызвать прерывание: гарантированный тройной фолт,
// который аппаратно перезапускает процессор.
void power_reboot(void) {
    uint8_t status;
    do {
        status = inb(0x64);
    } while (status & 0x02);
    outb(0x64, 0xFE);

    struct {
        uint16_t limit;
        uint32_t base;
    } __attribute__((packed)) bad_idt = { 0, 0 };

    __asm__ volatile ("cli");
    __asm__ volatile ("lidt %0" : : "m"(bad_idt));
    __asm__ volatile ("int3");

    for (;;) { __asm__ volatile ("hlt"); }
}
