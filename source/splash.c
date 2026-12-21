#include "screen.h"
#include "version.h"

static void print_string(const char *s) {
    while (*s) screen_putchar(*s++);
}

void show_splash(void) {
    screen_putchar('\n');
    print_string("Welcome to CelestiaOS " VERSION_STR "\n");
    print_string("Type 'help' to get started.\n");
    screen_putchar('\n');
}