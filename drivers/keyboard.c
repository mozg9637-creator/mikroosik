#include "keyboard.h"
#include "../kernel/io.h"
#include "../kernel/idt.h"

static volatile char last_char = 0;
static volatile int last_scancode = 0;
static int shift_pressed = 0;

static const char scancode_to_ascii[128] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0, 'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' ', 0,
};

static const char scancode_to_ascii_shift[128] = {
    0, 27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0, 'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' ', 0,
};

#define SC_LSHIFT_DOWN 0x2A
#define SC_LSHIFT_UP   0xAA
#define SC_RSHIFT_DOWN 0x36
#define SC_RSHIFT_UP   0xB6

static void keyboard_irq_handler(void) {
    uint8_t sc = inb(0x60);

    if (sc == SC_LSHIFT_DOWN || sc == SC_RSHIFT_DOWN) { shift_pressed = 1; return; }
    if (sc == SC_LSHIFT_UP || sc == SC_RSHIFT_UP)     { shift_pressed = 0; return; }

    if (sc & 0x80) return;

    last_scancode = sc;
    if (sc < 128) {
        last_char = shift_pressed ? scancode_to_ascii_shift[sc] : scancode_to_ascii[sc];
    }
}

void keyboard_init(void) {
    irq_install_handler(1, keyboard_irq_handler);
}

char keyboard_get_last_char(void) {
    char c = last_char;
    last_char = 0;
    return c;
}

int keyboard_get_scancode_event(void) {
    int sc = last_scancode;
    last_scancode = 0;
    return sc;
}
