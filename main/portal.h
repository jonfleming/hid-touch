#pragma once

#include "esp_err.h"

/* WPA2-PSK. Phone or PC joins this network, then opens http://192.168.4.1/ */
#define HID_AP_SSID "HID-Touch"
#define HID_AP_PASS "hid-touch"
#define HID_AP_IP "192.168.4.1"

/* Start the setup SoftAP and the macro page. Logs and returns on failure. */
esp_err_t portal_start(void);
