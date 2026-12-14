/* linux/input-event-codes.h on Windows: the evdev key and button numbers the common code passes to VirtualInput, whose Windows
   side (src/windows/virtual_input.cpp) turns them into virtual keys. Only the ones used are here, with evdev's values. */
#pragma once
#define KEY_ESC 1
#define KEY_BACKSPACE 14
#define KEY_TAB 15
#define KEY_ENTER 28
#define KEY_LEFTCTRL 29
#define KEY_LEFTSHIFT 42
#define KEY_LEFTALT 56
#define KEY_SPACE 57
#define KEY_UP 103
#define KEY_LEFT 105
#define KEY_RIGHT 106
#define KEY_DOWN 108
#define KEY_LEFTMETA 125
#define BTN_LEFT 0x110
#define BTN_RIGHT 0x111
#define BTN_MIDDLE 0x112
