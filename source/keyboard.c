#include "keyboard.h"

#define KEYBOARD_DATA_PORT 0x60
#define KEYBOARD_STATUS_PORT 0x64

static inline unsigned char inb(unsigned short port) {
    unsigned char ret;
    asm volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(unsigned short port, unsigned char val) {
    asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static char scancode_to_ascii(unsigned char scancode, int shift) {
    static const char unshifted[] = {
        0, 0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
        '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
        0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\',
        'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' ', 0,
        // more can be added
    };
    static const char shifted[] = {
        0, 0, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
        '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
        0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|',
        'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' ', 0,
    };
    if (scancode >= sizeof(unshifted)) return 0;
    return shift ? shifted[scancode] : unshifted[scancode];
}

static int shift_pressed = 0;

void keyboard_init(void) {
    // polling mode – nothing to init
}

int keyboard_read(void) {   // <-- changed from char to int
    if (!(inb(KEYBOARD_STATUS_PORT) & 0x01)) {
        return 0;
    }
    unsigned char scancode = inb(KEYBOARD_DATA_PORT);

    if (scancode & 0x80) {
        unsigned char key = scancode & 0x7F;
        if (key == 0x2A || key == 0x36) shift_pressed = 0;
        return 0;
    }

    if (scancode == 0x2A || scancode == 0x36) {
        shift_pressed = 1;
        return 0;
    }

    // Special keys
    if (scancode == 0x48) return KEY_UP;
    if (scancode == 0x50) return KEY_DOWN;
    if (scancode == 0x4B) return KEY_LEFT;
    if (scancode == 0x4D) return KEY_RIGHT;
    if (scancode == 0x49) return KEY_PGUP;
    if (scancode == 0x51) return KEY_PGDN;
    if (scancode == 0x0F) return KEY_TAB;

    return scancode_to_ascii(scancode, shift_pressed);
}