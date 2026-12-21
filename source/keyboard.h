#ifndef KEYBOARD_H
#define KEYBOARD_H

#define KEY_UP    -1
#define KEY_DOWN  -2
#define KEY_TAB   -3
#define KEY_LEFT  -4
#define KEY_RIGHT -5
#define KEY_PGUP  -6
#define KEY_PGDN  -7

void keyboard_init(void);
int keyboard_read(void);   // returns int to hold negative special keys

#endif