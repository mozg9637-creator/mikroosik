#include "mouse.h"
#include "../kernel/io.h"
#include "../kernel/idt.h"

static volatile mouse_state_t state = {0};
static int screen_w = 1024, screen_h = 768;

static uint8_t mouse_cycle = 0;
static int8_t  mouse_byte[3];

#define PS2_DATA    0x60
#define PS2_STATUS  0x64
#define PS2_CMD     0x64

static void mouse_wait_signal(uint8_t type) {
    uint32_t timeout = 100000;
    if (type == 0) {
        while (timeout-- && (inb(PS2_STATUS) & 0x02)) ;
    } else {
        while (timeout-- && !(inb(PS2_STATUS) & 0x01)) ;
    }
}

static void mouse_write(uint8_t data) {
    mouse_wait_signal(0);
    outb(PS2_CMD, 0xD4);
    mouse_wait_signal(0);
    outb(PS2_DATA, data);
}

static uint8_t mouse_read(void) {
    mouse_wait_signal(1);
    return inb(PS2_DATA);
}

static void mouse_irq_handler(void) {
    uint8_t data = inb(PS2_DATA);

    switch (mouse_cycle) {
        case 0:
            mouse_byte[0] = data;
            if (!(data & 0x08)) return;
            mouse_cycle++;
            break;
        case 1:
            mouse_byte[1] = data;
            mouse_cycle++;
            break;
        case 2:
            mouse_byte[2] = data;
            mouse_cycle = 0;

            // ФИКС ДЁРГАНЬЯ КУРСОРА: пакет из 3 байт может прийти повреждённым
            // (потерянное прерывание, шум на линии PS/2, коллизия с IRQ1).
            // Биты переполнения X/Y (5 и 6 в первом байте) — сигнал, что дельта
            // недостоверна. Раньше пакет всё равно применялся, из-за чего курсор
            // иногда "прыгал" на случайное большое расстояние и дёргался.
            // Теперь такие пакеты просто отбрасываются.
            if (mouse_byte[0] & 0xC0) {
                break;
            }

            {
                // mouse_byte[] хранится как int8_t, поэтому знак уже верно
                // восстанавливается при присвоении сырого байта (0..255) -
                // компилятор сам трактует значения 128..255 как -128..-1.
                // Раньше здесь ЕЩЁ РАЗ вычиталось 256 при установленном бите
                // знака (0x10/0x20) - двойная коррекция знака. Из-за этого
                // любая отрицательная дельта (движение влево/вверх) улетала
                // за диапазон вида -261 вместо, например, -5, и попадала под
                // фильтр выбросов (>200px) ниже - пакет просто отбрасывался.
                // Итог: курсор нормально ехал вправо/вниз, а влево/вверх -
                // дёргался и "залипал", т.к. эти пакеты игнорировались.
                int dx = mouse_byte[1];
                int dy = mouse_byte[2];

                // Дополнительная защита: единичный выброс дельты (>200px за один
                // пакет) почти всегда означает рассинхронизацию потока байт, а не
                // реальное движение мыши — игнорируем такой пакет, курсор останется
                // на месте на один кадр вместо рывка через весь экран.
                if (dx > 200 || dx < -200 || dy > 200 || dy < -200) {
                    break;
                }

                state.dx = dx;
                state.dy = -dy;
                state.x += dx;
                state.y -= dy;

                if (state.x < 0) state.x = 0;
                if (state.y < 0) state.y = 0;
                if (state.x >= screen_w) state.x = screen_w - 1;
                if (state.y >= screen_h) state.y = screen_h - 1;

                state.left_button  = mouse_byte[0] & 0x01;
                state.right_button = mouse_byte[0] & 0x02;
            }
            break;
    }
}

void mouse_init(int screen_width, int screen_height) {
    screen_w = screen_width;
    screen_h = screen_height;
    state.x = screen_width / 2;
    state.y = screen_height / 2;

    mouse_wait_signal(0);
    outb(PS2_CMD, 0xA8);

    mouse_wait_signal(0);
    outb(PS2_CMD, 0x20);
    uint8_t status = mouse_read();
    status |= 0x02;
    status &= ~0x20;
    mouse_wait_signal(0);
    outb(PS2_CMD, 0x60);
    mouse_wait_signal(0);
    outb(PS2_DATA, status);

    mouse_write(0xF6);
    mouse_read();

    mouse_write(0xF4);
    mouse_read();

    irq_install_handler(12, mouse_irq_handler);
}

mouse_state_t mouse_get_state(void) {
    return state;
}
