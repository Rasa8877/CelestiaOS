#include "screen.h"
#include <stdint.h>

#define VGA_ADDR 0xB8000
#define COLS 80
#define ROWS 25

/* Default attribute: white on black (0x0F) */
static uint8_t default_attr = 0x0F;

static volatile uint16_t *vga = (uint16_t*)VGA_ADDR;
static int cursor_row = 0, cursor_col = 0;

void screen_set_default_attr(uint8_t attr) {
    default_attr = attr;
}

static inline void outb(uint16_t port, uint8_t val) {
    asm volatile ("outb %0, %1" : : "a"(val), "d"(port));
}

static void update_hw_cursor(void) {
    uint16_t pos = cursor_row * COLS + cursor_col;
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void screen_init(void) {
    for (int i = 0; i < COLS * ROWS; i++) {
        vga[i] = (default_attr << 8) | ' ';
    }
    cursor_row = 0;
    cursor_col = 0;
    update_hw_cursor();
}

void screen_putchar(char c) {
    if (c == '\n') {
        cursor_row++;
        cursor_col = 0;
    } else if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
        } else if (cursor_row > 0) {
            cursor_row--;
            cursor_col = COLS - 1;
        }
        int idx = cursor_row * COLS + cursor_col;
        vga[idx] = (default_attr << 8) | ' ';
        update_hw_cursor();
        return;
    } else {
        int idx = cursor_row * COLS + cursor_col;
        vga[idx] = (default_attr << 8) | c;
        cursor_col++;
    }

    if (cursor_col >= COLS) {
        cursor_col = 0;
        cursor_row++;
    }
    if (cursor_row >= ROWS) {
        for (int row = 1; row < ROWS; row++) {
            for (int col = 0; col < COLS; col++) {
                vga[(row-1)*COLS + col] = vga[row*COLS + col];
            }
        }
        for (int col = 0; col < COLS; col++) {
            vga[(ROWS-1)*COLS + col] = (default_attr << 8) | ' ';
        }
        cursor_row = ROWS - 1;
        cursor_col = 0;
    }
    update_hw_cursor();
}

void screen_clear(void) {
    for (int i = 0; i < COLS * ROWS; i++) {
        vga[i] = (default_attr << 8) | ' ';
    }
    cursor_row = 0;
    cursor_col = 0;
    update_hw_cursor();
}

/* ... keep all other existing functions (screen_set_cursor, screen_scroll, screen_enable_cursor, screen_blackout, screen_get_cursor) unchanged ... */
void screen_set_cursor(int row, int col) {
    if (row < 0) row = 0;
    if (row >= ROWS) row = ROWS - 1;
    if (col < 0) col = 0;
    if (col >= COLS) col = COLS - 1;
    cursor_row = row;
    cursor_col = col;
    update_hw_cursor();
}

void screen_scroll(void) {
    // Already handled in screen_putchar; this is a no-op for compatibility
}

void screen_enable_cursor(int visible) {
    // In text mode, the cursor is always visible; we could hide it by setting the start scanline to 32
    // But for simplicity, we ignore this.
}

void screen_blackout(void) {
    // Clear screen with black background and black text (0x00)
    for (int i = 0; i < COLS * ROWS; i++) {
        vga[i] = 0x0000; // black on black
    }
    cursor_row = 0;
    cursor_col = 0;
    update_hw_cursor();
}

void screen_clear_line(int row) {
    if (row < 0 || row >= ROWS) return;
    for (int col = 0; col < COLS; col++) {
        vga[row * COLS + col] = (default_attr << 8) | ' ';
    }
}

void screen_get_cursor(int *row, int *col) {
    *row = cursor_row;
    *col = cursor_col;
}

void screen_set_bg_color(unsigned char r, unsigned char g, unsigned char b) {
    outb(0x3C8, 1);
    outb(0x3C9, r >> 2);
    outb(0x3C9, g >> 2);
    outb(0x3C9, b >> 2);

    default_attr = (default_attr & 0x0F) | 0x10;

    for (int i = 0; i < COLS * ROWS; i++) {
        uint16_t cell = vga[i];

        uint8_t attr = (uint8_t)(cell >> 8);
        attr = (attr & 0x0F) | 0x10;

        vga[i] = ((uint16_t)attr << 8) | (cell & 0x00FF);
    }
}

void screen_set_fg_color(unsigned char r, unsigned char g, unsigned char b) {
    outb(0x3C8, 15);
    outb(0x3C9, r >> 2);
    outb(0x3C9, g >> 2);
    outb(0x3C9, b >> 2);
}