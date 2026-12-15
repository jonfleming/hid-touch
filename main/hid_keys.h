#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* USB HID Keyboard/Keypad page (0x07). Modifier bits occupy report byte 0. */

#define KEY_MOD_LCTRL  0x01
#define KEY_MOD_LSHIFT 0x02
#define KEY_MOD_LALT   0x04
#define KEY_MOD_LGUI   0x08
#define KEY_MOD_RCTRL  0x10
#define KEY_MOD_RSHIFT 0x20
#define KEY_MOD_RALT   0x40
#define KEY_MOD_RGUI   0x80

#define KEY_A 0x04
#define KEY_1 0x1E
#define KEY_0 0x27
#define KEY_RETURN 0x28
#define KEY_ESCAPE 0x29
#define KEY_BACKSPACE 0x2A
#define KEY_TAB 0x2B
#define KEY_SPACE 0x2C
#define KEY_MINUS 0x2D
#define KEY_EQUAL 0x2E
#define KEY_LEFTBRACE 0x2F
#define KEY_RIGHTBRACE 0x30
#define KEY_BACKSLASH 0x31
#define KEY_HASH_TILDE 0x32
#define KEY_SEMICOLON 0x33
#define KEY_APOSTROPHE 0x34
#define KEY_GRAVE 0x35
#define KEY_COMMA 0x36
#define KEY_DOT 0x37
#define KEY_SLASH 0x38
#define KEY_CAPS_LOCK 0x39
#define KEY_F1 0x3A
#define KEY_F13 0x68
#define KEY_PRINT_SCREEN 0x46
#define KEY_SCROLL_LOCK 0x47
#define KEY_PAUSE 0x48
#define KEY_INSERT 0x49
#define KEY_HOME 0x4A
#define KEY_PAGE_UP 0x4B
#define KEY_DELETE 0x4C
#define KEY_END 0x4D
#define KEY_PAGE_DOWN 0x4E
#define KEY_RIGHT 0x4F
#define KEY_LEFT 0x50
#define KEY_DOWN 0x51
#define KEY_UP 0x52
#define KEY_NUM_LOCK 0x53
#define KEY_KP_SLASH 0x54
#define KEY_KP_ASTERISK 0x55
#define KEY_KP_MINUS 0x56
#define KEY_KP_PLUS 0x57
#define KEY_KP_ENTER 0x58
#define KEY_KP_1 0x59
#define KEY_KP_0 0x62
#define KEY_KP_DOT 0x63
#define KEY_NONUS_BACKSLASH 0x64
#define KEY_APPLICATION 0x65
#define KEY_POWER 0x66
#define KEY_KP_EQUAL 0x67
#define KEY_KP_COMMA 0x85
#define KEY_INTL1 0x87
#define KEY_LANG1 0x90

typedef enum {
    HID_TOKEN_KEY = 0,
    HID_TOKEN_MOD = 1,
} hid_token_kind_t;

/* Brace name such as "Enter", "Ctrl", "F5", or "NumpadEnter". */
bool hid_token_from_name(const char *name, size_t len, hid_token_kind_t *kind, uint8_t *value);

/* One typed character on a US keyboard. Sets shift when the character needs it. */
bool hid_token_from_char(char c, uint8_t *modifiers, uint8_t *key);
