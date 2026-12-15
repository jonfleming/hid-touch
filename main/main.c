#include "hid_keyboard.h"
#include "macro.h"
#include "portal.h"

#include "bsp/esp-bsp.h"
#include "driver/i2c_master.h"
#include "esp_io_expander_tca9554.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nvs_flash.h"

#define TAG "app"

#define PAD_SIZE 100

typedef struct {
    const char *symbol;
    const char *name;
    pad_id_t pad;
    int x;
    int y;
} pad_key_t;

/* Clockwise from the top: Up, Right, Down, Left. */
static const pad_key_t s_keys[] = {
    {LV_SYMBOL_UP, "Up", PAD_UP, 134, 68},
    {LV_SYMBOL_RIGHT, "Right", PAD_RIGHT, 254, 178},
    {LV_SYMBOL_DOWN, "Down", PAD_DOWN, 134, 288},
    {LV_SYMBOL_LEFT, "Left", PAD_LEFT, 14, 178},
};

static lv_obj_t *s_status;

#if LV_FONT_MONTSERRAT_48
#define KEY_FONT (&lv_font_montserrat_48)
#elif LV_FONT_MONTSERRAT_24
#define KEY_FONT (&lv_font_montserrat_24)
#else
#define KEY_FONT LV_FONT_DEFAULT
#endif

#if LV_FONT_MONTSERRAT_24
#define TITLE_FONT (&lv_font_montserrat_24)
#else
#define TITLE_FONT LV_FONT_DEFAULT
#endif

#if LV_FONT_MONTSERRAT_14
#define FOOT_FONT (&lv_font_montserrat_14)
#else
#define FOOT_FONT LV_FONT_DEFAULT
#endif

static void set_status(const char *text, uint32_t color)
{
    lv_label_set_text(s_status, text);
    lv_obj_set_style_text_color(s_status, lv_color_hex(color), LV_PART_MAIN);
}

static void status_timer(lv_timer_t *timer)
{
    (void)timer;
    hid_keyboard_poll();
    if (s_status == NULL) {
        return;
    }
    if (hid_keyboard_is_connected()) {
        set_status("Connected", 0x3DDC97);
    } else {
        set_status("Not connected", 0xE6A23C);
    }
}

static void key_event(lv_event_t *event)
{
    const pad_id_t pad = (pad_id_t)(uintptr_t)lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        macro_on_press(pad);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        macro_on_release(pad);
    }
}

static void style_label(lv_obj_t *label, const lv_font_t *font)
{
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
}

static void create_key(const pad_key_t *key)
{
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_pos(button, key->x, key->y);
    lv_obj_set_size(button, PAD_SIZE, PAD_SIZE);
    lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(button, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 4, LV_PART_MAIN);
    lv_obj_set_style_radius(button, 28, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x161616), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x2F6FED), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(0x2C2C2C), LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(0x9DB7FF), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *symbol = lv_label_create(button);
    lv_label_set_text(symbol, key->symbol);
    style_label(symbol, KEY_FONT);

    lv_obj_t *name = lv_label_create(button);
    lv_label_set_text(name, key->name);
    style_label(name, LV_FONT_DEFAULT);

    void *pad = (void *)(uintptr_t)key->pad;
    lv_obj_add_event_cb(button, key_event, LV_EVENT_PRESSED, pad);
    lv_obj_add_event_cb(button, key_event, LV_EVENT_RELEASED, pad);
    lv_obj_add_event_cb(button, key_event, LV_EVENT_PRESS_LOST, pad);
}

static void create_ui(void)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, HID_TOUCH_DEVICE_NAME);
    style_label(title, TITLE_FONT);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);

    s_status = lv_label_create(screen);
    lv_label_set_text(s_status, "Starting");
    style_label(s_status, LV_FONT_DEFAULT);
    lv_obj_set_style_text_color(s_status, lv_color_hex(0xE6A23C), LV_PART_MAIN);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 36);

    for (size_t i = 0; i < sizeof(s_keys) / sizeof(s_keys[0]); i++) {
        create_key(&s_keys[i]);
    }

    lv_obj_t *ssid = lv_label_create(screen);
    lv_label_set_text(ssid, HID_AP_SSID);
    style_label(ssid, FOOT_FONT);
    lv_obj_set_style_text_color(ssid, lv_color_hex(0xAAAAAA), LV_PART_MAIN);
    lv_obj_align(ssid, LV_ALIGN_BOTTOM_MID, 0, -22);

    lv_obj_t *portal = lv_label_create(screen);
    lv_label_set_text(portal, HID_AP_PASS "   " HID_AP_IP);
    style_label(portal, FOOT_FONT);
    lv_obj_set_style_text_color(portal, lv_color_hex(0xAAAAAA), LV_PART_MAIN);
    lv_obj_align(portal, LV_ALIGN_BOTTOM_MID, 0, -4);

    lv_timer_create(status_timer, 100, NULL);
}

static void log_i2c(uint8_t addr, const char *name)
{
    esp_err_t err = i2c_master_probe(bsp_i2c_get_handle(), addr, 50);
    ESP_LOGI(TAG, "I2C 0x%02X %-8s %s", addr, name, err == ESP_OK ? "ok" : esp_err_to_name(err));
}

/*
 * EXIO0 is the panel reset, EXIO1 is the panel power enable, and EXIO2 is the
 * touch reset. The BSP never drives them, so the CST820 stays silent and the
 * touch probe aborts the boot.
 */
static void release_panel_and_touch(void)
{
    esp_err_t err = bsp_i2c_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C init failed: %s", esp_err_to_name(err));
        return;
    }

    esp_io_expander_handle_t expander = NULL;
    err = esp_io_expander_new_i2c_tca9554(bsp_i2c_get_handle(), ESP_IO_EXPANDER_I2C_TCA9554_ADDRESS_000, &expander);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TCA9554 not found: %s", esp_err_to_name(err));
    } else {
        const uint32_t reset_pins = IO_EXPANDER_PIN_NUM_0 | IO_EXPANDER_PIN_NUM_1 | IO_EXPANDER_PIN_NUM_2;
        err = esp_io_expander_set_dir(expander, reset_pins, IO_EXPANDER_OUTPUT);
        if (err == ESP_OK) {
            err = esp_io_expander_set_dir(expander, IO_EXPANDER_PIN_NUM_4, IO_EXPANDER_INPUT);
        }
        if (err == ESP_OK) {
            err = esp_io_expander_set_level(expander, reset_pins, 1);
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        if (err == ESP_OK) {
            err = esp_io_expander_set_level(expander, reset_pins, 0);
            vTaskDelay(pdMS_TO_TICKS(300));
        }
        if (err == ESP_OK) {
            err = esp_io_expander_set_level(expander, reset_pins, 1);
            vTaskDelay(pdMS_TO_TICKS(200));
            ESP_LOGI(TAG, "panel power and touch reset released");
        } else {
            ESP_LOGE(TAG, "touch reset failed: %s", esp_err_to_name(err));
        }
    }

    log_i2c(0x15, "CST820");
    log_i2c(0x38, "FT3168");
    log_i2c(0x20, "TCA9554");
    log_i2c(0x34, "AXP2101");
}

static void start_display(void)
{
    release_panel_and_touch();

    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    bool touch_ready = i2c_master_probe(bus, 0x15, 50) == ESP_OK || i2c_master_probe(bus, 0x38, 50) == ESP_OK;
    if (!touch_ready) {
        ESP_LOGE(TAG, "touch controller is still silent, so the display was not started");
        return;
    }

    lv_display_t *display = bsp_display_start();
    if (display == NULL) {
        ESP_LOGE(TAG, "display failed to start");
        return;
    }

    esp_err_t err = bsp_display_backlight_on();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "panel on: %s", esp_err_to_name(err));
    }
    err = bsp_display_brightness_set(80);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "brightness: %s", esp_err_to_name(err));
    }

    if (!bsp_display_lock(0)) {
        ESP_LOGE(TAG, "could not lock the display");
        return;
    }
    create_ui();
    bsp_display_unlock();
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    err = hid_keyboard_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BLE keyboard failed: %s", esp_err_to_name(err));
    }

    err = macro_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "macros failed: %s", esp_err_to_name(err));
    }

    start_display();

    err = portal_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "setup page failed: %s", esp_err_to_name(err));
    }
}
