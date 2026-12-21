#ifndef SCREEN_H
#define SCREEN_H

#include <stdint.h>

void screen_init(void);
void screen_putchar(char c);
void screen_set_cursor(int row, int col);
void screen_scroll(void);
void screen_clear(void);
void screen_clear_line(int row);
void screen_enable_cursor(int visible);
void screen_set_bg_color(unsigned char r, unsigned char g, unsigned char b);
void screen_set_fg_color(unsigned char r, unsigned char g, unsigned char b);
void screen_blackout(void);
void screen_get_cursor(int *row, int *col);

/* New: set the default attribute (foreground/background) */
void screen_set_default_attr(uint8_t attr);

#endif