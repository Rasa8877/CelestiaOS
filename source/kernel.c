#include <stdint.h>
#include "screen.h"
#include "keyboard.h"
#include "shell.h"
#include "varstore.h"
#include "splash.h"
#include "version.h"
#include <stddef.h>

// strcmp helper
static int strcmp(const char *s1, const char *s2) {
    while (*s1 && *s2 && *s1 == *s2) { s1++; s2++; }
    return *s1 - *s2;
}

// I/O and reboot helpers
static inline void outb(unsigned short port, unsigned char val) {
    asm volatile ("outb %0, %1" : : "a"(val), "d"(port));
}

// Turn string into integer
unsigned char string_to_uint8(const char *str) {
    int result = 0;
    int i = 0;

    while (str[i] != '\0')
    {
        int digit = str[i] - '0';

        result = result * 10 + digit;

        i++;
    }
    return result;
}

static void reboot(void) {
    outb(0x64, 0xFE);
    asm volatile ("cli; hlt");
}

// Theme selector (first boot)
static void theme_selector(void) {
    screen_clear();

    const char *msg = "Choose your theme:\n";
    while (*msg) screen_putchar(*msg++);

    const char *opts = "1 - White on Black\n2 - Green on Black\n3 - Amber on Black\n4 - Opposite White (white bg, black text)\n\nCelestia > ";
    while (*opts) screen_putchar(*opts++);

    int choice = 0;
    while (1) {
        int c = keyboard_read();
        if (c == '1') { choice = 1; break; }
        else if (c == '2') { choice = 2; break; }
        else if (c == '3') { choice = 3; break; }
        else if (c == '4') { choice = 4; break; }
    }

    if (choice == 1) {
        varstore_set("__theme", "white");
    } else if (choice == 2) {
        varstore_set("__theme", "green");
    } else if (choice == 3) {
        varstore_set("__theme", "amber");
    } else {
        varstore_set("__theme", "op_white");
    }
    varstore_flush();

    screen_putchar('\n');
    const char *done = "Theme saved. Rebooting...\n";
    while (*done) screen_putchar(*done++);

    reboot();   // never returns
}

// ---------- Kernel Entry ----------
void kernel_main(unsigned int magic, unsigned int addr) {
    // Set default attribute (white on black)
    screen_set_default_attr(0x0F);
    screen_init();

    keyboard_init();
    varstore_init();

    // Check if theme is already set
    const char *theme = varstore_get("__theme");
    if (!theme || theme[0] == '\0') {
        theme_selector();   // this will never return
    }


    // Apply theme
    if (strcmp(theme, "green") == 0) {
        screen_set_default_attr(0x02);   // green on black
    } else if (strcmp(theme, "amber") == 0) {
        screen_set_default_attr(0x0E);   // amber (yellow) on black
        // optionally reprogram palette to orange here
    } else if (strcmp(theme, "op_white") == 0) {
        screen_set_default_attr(0x70);   // light gray bg, black text
        // Reprogram color 7 (light gray) to pure white
        outb(0x3C8, 7);
        outb(0x3C9, 255 >> 2);   // R
        outb(0x3C9, 255 >> 2);   // G
        outb(0x3C9, 255 >> 2);   // B
    } else {
        screen_set_default_attr(0x0F);   // white on black (default)
    }
    screen_clear();

    // Save custom background
    const char *bg_r = varstore_get("__bg_r");
    const char *bg_g = varstore_get("__bg_g");
    const char *bg_b = varstore_get("__bg_b");
    if (bg_r != NULL && bg_g != NULL && bg_b != NULL) {
        unsigned char _bg_r = string_to_uint8(bg_r);
        unsigned char _bg_g = string_to_uint8(bg_g);
        unsigned char _bg_b = string_to_uint8(bg_b);

        screen_set_bg_color(_bg_r, _bg_g, _bg_b);
    }

    // Boot normally
    show_splash();
    shell_run();

    while (1) asm volatile ("cli; hlt");
}