#pragma once

#include <stddef.h>

#include "esp_err.h"

typedef enum {
    PAD_UP = 0,
    PAD_RIGHT,
    PAD_DOWN,
    PAD_LEFT,
    PAD_COUNT
} pad_id_t;

#define MACRO_TEXT_MAX 128

esp_err_t macro_init(void);

/* Copy the stored text under the config lock. */
void macro_copy(pad_id_t pad, char *out, size_t out_len);

/*
 * Replace every pad. texts has PAD_COUNT strings. On failure nothing is stored
 * and err receives a short reason.
 */
esp_err_t macro_save_all(const char *const texts[PAD_COUNT], char *err, size_t err_len);

/* Finger down. A lone key is held until release. A chord or sequence taps once. */
void macro_on_press(pad_id_t pad);
void macro_on_release(pad_id_t pad);
