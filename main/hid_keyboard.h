#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#define HID_TOUCH_DEVICE_NAME "HID Touch"

#define HID_KEY_RIGHT 0x4F
#define HID_KEY_LEFT  0x50
#define HID_KEY_DOWN  0x51
#define HID_KEY_UP    0x52

/* Start advertising as a BLE HID keyboard. Bonds are stored in NVS. */
esp_err_t hid_keyboard_start(void);

/* True after the link is encrypted. Key reports are sent only then. */
bool hid_keyboard_is_connected(void);

/* Send one keyboard report: modifier bits in byte 0, one usage in the key array. */
void hid_keyboard_send(uint8_t modifiers, uint8_t key);

/* Send an empty report so the host releases every key. */
void hid_keyboard_release(void);

/* Send a pending report after the host subscribes. Call from the LVGL task. */
void hid_keyboard_poll(void);
