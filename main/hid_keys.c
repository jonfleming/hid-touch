#include "hid_keys.h"

#include <ctype.h>
#include <string.h>

typedef struct {
    const char *name;
    uint8_t kind;
    uint8_t value;
} hid_alias_t;

static const hid_alias_t s_aliases[] = {
    {"ctrl", HID_TOKEN_MOD, KEY_MOD_LCTRL},
    {"lctrl", HID_TOKEN_MOD, KEY_MOD_LCTRL},
    {"control", HID_TOKEN_MOD, KEY_MOD_LCTRL},
    {"lcontrol", HID_TOKEN_MOD, KEY_MOD_LCTRL},
    {"rctrl", HID_TOKEN_MOD, KEY_MOD_RCTRL},
    {"rcontrol", HID_TOKEN_MOD, KEY_MOD_RCTRL},
    {"shift", HID_TOKEN_MOD, KEY_MOD_LSHIFT},
    {"lshift", HID_TOKEN_MOD, KEY_MOD_LSHIFT},
    {"rshift", HID_TOKEN_MOD, KEY_MOD_RSHIFT},
    {"alt", HID_TOKEN_MOD, KEY_MOD_LALT},
    {"lalt", HID_TOKEN_MOD, KEY_MOD_LALT},
    {"ralt", HID_TOKEN_MOD, KEY_MOD_RALT},
    {"altgr", HID_TOKEN_MOD, KEY_MOD_RALT},
    {"win", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"lwin", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"gui", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"lgui", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"cmd", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"meta", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"super", HID_TOKEN_MOD, KEY_MOD_LGUI},
    {"rwin", HID_TOKEN_MOD, KEY_MOD_RGUI},
    {"rgui", HID_TOKEN_MOD, KEY_MOD_RGUI},

    {"enter", HID_TOKEN_KEY, KEY_RETURN},
    {"return", HID_TOKEN_KEY, KEY_RETURN},
    {"esc", HID_TOKEN_KEY, KEY_ESCAPE},
    {"escape", HID_TOKEN_KEY, KEY_ESCAPE},
    {"bs", HID_TOKEN_KEY, KEY_BACKSPACE},
    {"bksp", HID_TOKEN_KEY, KEY_BACKSPACE},
    {"backspace", HID_TOKEN_KEY, KEY_BACKSPACE},
    {"tab", HID_TOKEN_KEY, KEY_TAB},
    {"space", HID_TOKEN_KEY, KEY_SPACE},
    {"spc", HID_TOKEN_KEY, KEY_SPACE},
    {"up", HID_TOKEN_KEY, KEY_UP},
    {"down", HID_TOKEN_KEY, KEY_DOWN},
    {"left", HID_TOKEN_KEY, KEY_LEFT},
    {"right", HID_TOKEN_KEY, KEY_RIGHT},
    {"home", HID_TOKEN_KEY, KEY_HOME},
    {"end", HID_TOKEN_KEY, KEY_END},
    {"pgup", HID_TOKEN_KEY, KEY_PAGE_UP},
    {"pageup", HID_TOKEN_KEY, KEY_PAGE_UP},
    {"pgdn", HID_TOKEN_KEY, KEY_PAGE_DOWN},
    {"pgdown", HID_TOKEN_KEY, KEY_PAGE_DOWN},
    {"pagedown", HID_TOKEN_KEY, KEY_PAGE_DOWN},
    {"ins", HID_TOKEN_KEY, KEY_INSERT},
    {"insert", HID_TOKEN_KEY, KEY_INSERT},
    {"del", HID_TOKEN_KEY, KEY_DELETE},
    {"delete", HID_TOKEN_KEY, KEY_DELETE},
    {"capslock", HID_TOKEN_KEY, KEY_CAPS_LOCK},
    {"caps", HID_TOKEN_KEY, KEY_CAPS_LOCK},
    {"scrolllock", HID_TOKEN_KEY, KEY_SCROLL_LOCK},
    {"numlock", HID_TOKEN_KEY, KEY_NUM_LOCK},
    {"printscreen", HID_TOKEN_KEY, KEY_PRINT_SCREEN},
    {"prtsc", HID_TOKEN_KEY, KEY_PRINT_SCREEN},
    {"prtscr", HID_TOKEN_KEY, KEY_PRINT_SCREEN},
    {"snapshot", HID_TOKEN_KEY, KEY_PRINT_SCREEN},
    {"pause", HID_TOKEN_KEY, KEY_PAUSE},
    {"break", HID_TOKEN_KEY, KEY_PAUSE},
    {"app", HID_TOKEN_KEY, KEY_APPLICATION},
    {"apps", HID_TOKEN_KEY, KEY_APPLICATION},
    {"menu", HID_TOKEN_KEY, KEY_APPLICATION},
    {"application", HID_TOKEN_KEY, KEY_APPLICATION},
    {"power", HID_TOKEN_KEY, KEY_POWER},
    {"minus", HID_TOKEN_KEY, KEY_MINUS},
    {"hyphen", HID_TOKEN_KEY, KEY_MINUS},
    {"dash", HID_TOKEN_KEY, KEY_MINUS},
    {"equal", HID_TOKEN_KEY, KEY_EQUAL},
    {"equals", HID_TOKEN_KEY, KEY_EQUAL},
    {"lbracket", HID_TOKEN_KEY, KEY_LEFTBRACE},
    {"leftbrace", HID_TOKEN_KEY, KEY_LEFTBRACE},
    {"openbracket", HID_TOKEN_KEY, KEY_LEFTBRACE},
    {"rbracket", HID_TOKEN_KEY, KEY_RIGHTBRACE},
    {"rightbrace", HID_TOKEN_KEY, KEY_RIGHTBRACE},
    {"closebracket", HID_TOKEN_KEY, KEY_RIGHTBRACE},
    {"backslash", HID_TOKEN_KEY, KEY_BACKSLASH},
    {"hash", HID_TOKEN_KEY, KEY_HASH_TILDE},
    {"nonus", HID_TOKEN_KEY, KEY_HASH_TILDE},
    {"semicolon", HID_TOKEN_KEY, KEY_SEMICOLON},
    {"quote", HID_TOKEN_KEY, KEY_APOSTROPHE},
    {"apostrophe", HID_TOKEN_KEY, KEY_APOSTROPHE},
    {"grave", HID_TOKEN_KEY, KEY_GRAVE},
    {"backtick", HID_TOKEN_KEY, KEY_GRAVE},
    {"comma", HID_TOKEN_KEY, KEY_COMMA},
    {"dot", HID_TOKEN_KEY, KEY_DOT},
    {"period", HID_TOKEN_KEY, KEY_DOT},
    {"slash", HID_TOKEN_KEY, KEY_SLASH},
    {"nonusbackslash", HID_TOKEN_KEY, KEY_NONUS_BACKSLASH},
    {"intlbackslash", HID_TOKEN_KEY, KEY_NONUS_BACKSLASH},
    {"intl1", HID_TOKEN_KEY, KEY_INTL1},
    {"intl2", HID_TOKEN_KEY, KEY_INTL1 + 1},
    {"intl3", HID_TOKEN_KEY, KEY_INTL1 + 2},
    {"intl4", HID_TOKEN_KEY, KEY_INTL1 + 3},
    {"intl5", HID_TOKEN_KEY, KEY_INTL1 + 4},
    {"intl6", HID_TOKEN_KEY, KEY_INTL1 + 5},
    {"lang1", HID_TOKEN_KEY, KEY_LANG1},
    {"lang2", HID_TOKEN_KEY, KEY_LANG1 + 1},
    {"lang3", HID_TOKEN_KEY, KEY_LANG1 + 2},
    {"lang4", HID_TOKEN_KEY, KEY_LANG1 + 3},
    {"lang5", HID_TOKEN_KEY, KEY_LANG1 + 4},
};

static bool normalize_name(const char *name, size_t len, char *out, size_t out_len)
{
    if (len == 1 && !isalnum((unsigned char)name[0])) {
        if (out_len < 2) {
            return false;
        }
        out[0] = name[0];
        out[1] = '\0';
        return true;
    }

    size_t used = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c == ' ' || c == '_' || c == '-') {
            continue;
        }
        if (used + 1 >= out_len) {
            return false;
        }
        out[used++] = (char)tolower(c);
    }
    if (used == 0) {
        return false;
    }
    out[used] = '\0';
    return true;
}

static bool function_key(const char *name, uint8_t *key)
{
    if (name[0] != 'f' || !isdigit((unsigned char)name[1])) {
        return false;
    }
    int number = 0;
    for (const char *p = name + 1; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
        number = number * 10 + (*p - '0');
    }
    if (number >= 1 && number <= 12) {
        *key = (uint8_t)(KEY_F1 + number - 1);
        return true;
    }
    if (number >= 13 && number <= 24) {
        *key = (uint8_t)(KEY_F13 + number - 13);
        return true;
    }
    return false;
}

static bool numpad_key(const char *name, uint8_t *key)
{
    const char *rest = NULL;
    if (strncmp(name, "numpad", 6) == 0) {
        rest = name + 6;
    } else if (strncmp(name, "kp", 2) == 0) {
        rest = name + 2;
    } else {
        return false;
    }
    if (rest[0] >= '0' && rest[0] <= '9' && rest[1] == '\0') {
        *key = rest[0] == '0' ? KEY_KP_0 : (uint8_t)(KEY_KP_1 + (rest[0] - '1'));
        return true;
    }
    if (strcmp(rest, "div") == 0 || strcmp(rest, "slash") == 0) {
        *key = KEY_KP_SLASH;
        return true;
    }
    if (strcmp(rest, "mult") == 0 || strcmp(rest, "mul") == 0 || strcmp(rest, "asterisk") == 0 || strcmp(rest, "star") == 0) {
        *key = KEY_KP_ASTERISK;
        return true;
    }
    if (strcmp(rest, "sub") == 0 || strcmp(rest, "minus") == 0) {
        *key = KEY_KP_MINUS;
        return true;
    }
    if (strcmp(rest, "add") == 0 || strcmp(rest, "plus") == 0) {
        *key = KEY_KP_PLUS;
        return true;
    }
    if (strcmp(rest, "enter") == 0 || strcmp(rest, "return") == 0) {
        *key = KEY_KP_ENTER;
        return true;
    }
    if (strcmp(rest, "dot") == 0 || strcmp(rest, "period") == 0 || strcmp(rest, "del") == 0 || strcmp(rest, "delete") == 0) {
        *key = KEY_KP_DOT;
        return true;
    }
    if (strcmp(rest, "equal") == 0 || strcmp(rest, "equals") == 0) {
        *key = KEY_KP_EQUAL;
        return true;
    }
    if (strcmp(rest, "comma") == 0) {
        *key = KEY_KP_COMMA;
        return true;
    }
    return false;
}

bool hid_token_from_name(const char *name, size_t len, hid_token_kind_t *kind, uint8_t *value)
{
    char normalized[32];
    if (!normalize_name(name, len, normalized, sizeof(normalized))) {
        return false;
    }
    uint8_t key = 0;
    if (function_key(normalized, &key) || numpad_key(normalized, &key)) {
        *kind = HID_TOKEN_KEY;
        *value = key;
        return true;
    }
    for (size_t i = 0; i < sizeof(s_aliases) / sizeof(s_aliases[0]); i++) {
        if (strcmp(normalized, s_aliases[i].name) == 0) {
            *kind = (hid_token_kind_t)s_aliases[i].kind;
            *value = s_aliases[i].value;
            return true;
        }
    }
    return false;
}

bool hid_token_from_char(char c, uint8_t *modifiers, uint8_t *key)
{
    if (c >= 'a' && c <= 'z') {
        *key = (uint8_t)(KEY_A + (c - 'a'));
        return true;
    }
    if (c >= 'A' && c <= 'Z') {
        *modifiers |= KEY_MOD_LSHIFT;
        *key = (uint8_t)(KEY_A + (c - 'A'));
        return true;
    }
    if (c >= '1' && c <= '9') {
        *key = (uint8_t)(KEY_1 + (c - '1'));
        return true;
    }
    if (c == '0') {
        *key = KEY_0;
        return true;
    }

    uint8_t plain = 0;
    uint8_t shifted = 0;
    switch (c) {
    case ' ': plain = KEY_SPACE; break;
    case '-': plain = KEY_MINUS; break;
    case '=': plain = KEY_EQUAL; break;
    case '[': plain = KEY_LEFTBRACE; break;
    case ']': plain = KEY_RIGHTBRACE; break;
    case '\\': plain = KEY_BACKSLASH; break;
    case ';': plain = KEY_SEMICOLON; break;
    case '\'': plain = KEY_APOSTROPHE; break;
    case '`': plain = KEY_GRAVE; break;
    case ',': plain = KEY_COMMA; break;
    case '.': plain = KEY_DOT; break;
    case '/': plain = KEY_SLASH; break;
    case '!': shifted = KEY_1; break;
    case '@': shifted = KEY_1 + 1; break;
    case '#': shifted = KEY_1 + 2; break;
    case '$': shifted = KEY_1 + 3; break;
    case '%': shifted = KEY_1 + 4; break;
    case '^': shifted = KEY_1 + 5; break;
    case '&': shifted = KEY_1 + 6; break;
    case '*': shifted = KEY_1 + 7; break;
    case '(': shifted = KEY_1 + 8; break;
    case ')': shifted = KEY_0; break;
    case '_': shifted = KEY_MINUS; break;
    case '+': shifted = KEY_EQUAL; break;
    case '{': shifted = KEY_LEFTBRACE; break;
    case '}': shifted = KEY_RIGHTBRACE; break;
    case '|': shifted = KEY_BACKSLASH; break;
    case ':': shifted = KEY_SEMICOLON; break;
    case '"': shifted = KEY_APOSTROPHE; break;
    case '~': shifted = KEY_GRAVE; break;
    case '<': shifted = KEY_COMMA; break;
    case '>': shifted = KEY_DOT; break;
    case '?': shifted = KEY_SLASH; break;
    default: return false;
    }
    if (shifted != 0) {
        *modifiers |= KEY_MOD_LSHIFT;
        *key = shifted;
        return true;
    }
    *key = plain;
    return plain != 0;
}
