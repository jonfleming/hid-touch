#include "macro.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hid_keyboard.h"
#include "hid_keys.h"
#include "nvs.h"
#include "esp_log.h"

#define TAG "macro"
#define MACRO_MAX_STEPS 32
#define MACRO_NVS_NS "pad"

typedef struct {
    uint8_t modifiers;
    uint8_t key;
} macro_step_t;

typedef struct {
    uint8_t count;
    macro_step_t steps[MACRO_MAX_STEPS];
} macro_prog_t;

typedef struct {
    uint8_t count;
    macro_step_t steps[MACRO_MAX_STEPS];
} macro_job_t;

static const char *const s_labels[PAD_COUNT] = {"Up", "Right", "Down", "Left"};
static const char *const s_nvs_keys[PAD_COUNT] = {"up", "right", "down", "left"};
static const char *const s_defaults[PAD_COUNT] = {"{Up}", "{Right}", "{Down}", "{Left}"};

static char s_text[PAD_COUNT][MACRO_TEXT_MAX];
static macro_prog_t s_prog[PAD_COUNT];
static SemaphoreHandle_t s_mu;
static QueueHandle_t s_jobs;
static volatile bool s_busy;
static int8_t s_held = -1;

static void set_err(char *err, size_t err_len, const char *text)
{
    if (err != NULL && err_len > 0) {
        snprintf(err, err_len, "%s", text);
    }
}

static bool emit_step(macro_prog_t *prog, uint8_t modifiers, uint8_t key, const char *label, char *err, size_t err_len)
{
    if (prog->count >= MACRO_MAX_STEPS) {
        snprintf(err, err_len, "%s: too many keys (max %d)", label, MACRO_MAX_STEPS);
        return false;
    }
    prog->steps[prog->count].modifiers = modifiers;
    prog->steps[prog->count].key = key;
    prog->count++;
    return true;
}

static esp_err_t compile_macro(const char *text, const char *label, macro_prog_t *prog, char *err, size_t err_len)
{
    memset(prog, 0, sizeof(*prog));
    if (text == NULL) {
        text = "";
    }
    const char *p = text;
    uint8_t mods = 0;

    while (*p != '\0') {
        if (*p == '\r' || *p == '\n') {
            p++;
            continue;
        }
        if (*p == '{') {
            /* AHK writes a literal brace as {{} or {}}. */
            if ((p[1] == '{' || p[1] == '}') && p[2] == '}') {
                uint8_t extra = 0;
                uint8_t key = 0;
                if (!hid_token_from_char(p[1], &extra, &key) ||
                    !emit_step(prog, (uint8_t)(mods | extra), key, label, err, err_len)) {
                    if (err[0] == '\0') {
                        snprintf(err, err_len, "%s: unknown key", label);
                    }
                    return ESP_ERR_INVALID_ARG;
                }
                mods = 0;
                p += 3;
                continue;
            }
            const char *end = strchr(p + 1, '}');
            if (end == NULL) {
                snprintf(err, err_len, "%s: unclosed brace", label);
                return ESP_ERR_INVALID_ARG;
            }
            const char *name = p + 1;
            size_t name_len = (size_t)(end - name);
            p = end + 1;
            if (name_len == 1 && !isalnum((unsigned char)name[0])) {
                uint8_t extra = 0;
                uint8_t key = 0;
                if (!hid_token_from_char(name[0], &extra, &key) ||
                    !emit_step(prog, (uint8_t)(mods | extra), key, label, err, err_len)) {
                    if (err[0] == '\0') {
                        snprintf(err, err_len, "%s: unknown key {%c}", label, name[0]);
                    }
                    return ESP_ERR_INVALID_ARG;
                }
                mods = 0;
                continue;
            }
            hid_token_kind_t kind = HID_TOKEN_KEY;
            uint8_t value = 0;
            if (!hid_token_from_name(name, name_len, &kind, &value)) {
                snprintf(err, err_len, "%s: unknown key {%.*s}", label, (int)name_len, name);
                return ESP_ERR_INVALID_ARG;
            }
            if (kind == HID_TOKEN_MOD) {
                mods |= value;
                continue;
            }
            if (!emit_step(prog, mods, value, label, err, err_len)) {
                return ESP_ERR_INVALID_ARG;
            }
            mods = 0;
            continue;
        }

        uint8_t extra = 0;
        uint8_t key = 0;
        if (!hid_token_from_char(*p, &extra, &key) ||
            !emit_step(prog, (uint8_t)(mods | extra), key, label, err, err_len)) {
            if (err[0] == '\0') {
                snprintf(err, err_len, "%s: unsupported character", label);
            }
            return ESP_ERR_INVALID_ARG;
        }
        mods = 0;
        p++;
    }

    if (mods != 0 && !emit_step(prog, mods, 0, label, err, err_len)) {
        return ESP_ERR_INVALID_ARG;
    }
    err[0] = '\0';
    return ESP_OK;
}

static void play_job(const macro_job_t *job)
{
    if (!hid_keyboard_is_connected()) {
        return;
    }
    for (uint8_t i = 0; i < job->count; i++) {
        hid_keyboard_send(job->steps[i].modifiers, job->steps[i].key);
        vTaskDelay(pdMS_TO_TICKS(40));
        hid_keyboard_release();
        if ((uint8_t)(i + 1) < job->count) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}

static void macro_task(void *arg)
{
    (void)arg;
    macro_job_t job;
    while (xQueueReceive(s_jobs, &job, portMAX_DELAY) == pdTRUE) {
        play_job(&job);
        s_busy = false;
    }
}

static void use_default(pad_id_t pad)
{
    snprintf(s_text[pad], MACRO_TEXT_MAX, "%s", s_defaults[pad]);
    char message[96];
    if (compile_macro(s_text[pad], s_labels[pad], &s_prog[pad], message, sizeof(message)) != ESP_OK) {
        ESP_LOGE(TAG, "default %s: %s", s_labels[pad], message);
    }
}

static void load_one(nvs_handle_t nvs, pad_id_t pad)
{
    size_t length = MACRO_TEXT_MAX;
    if (nvs_get_str(nvs, s_nvs_keys[pad], s_text[pad], &length) != ESP_OK) {
        use_default(pad);
        return;
    }
    char message[96];
    if (compile_macro(s_text[pad], s_labels[pad], &s_prog[pad], message, sizeof(message)) != ESP_OK) {
        ESP_LOGW(TAG, "stored %s macro rejected (%s); using default", s_labels[pad], message);
        use_default(pad);
    }
}

esp_err_t macro_init(void)
{
    s_mu = xSemaphoreCreateMutex();
    s_jobs = xQueueCreate(1, sizeof(macro_job_t));
    if (s_mu == NULL || s_jobs == NULL) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(macro_task, "macro", 3072, NULL, 4, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(MACRO_NVS_NS, NVS_READONLY, &nvs);
    if (err == ESP_OK) {
        for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
            load_one(nvs, pad);
        }
        nvs_close(nvs);
    } else {
        for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
            use_default(pad);
        }
    }
    return ESP_OK;
}

void macro_copy(pad_id_t pad, char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }
    out[0] = '\0';
    if (pad >= PAD_COUNT) {
        return;
    }
    if (s_mu != NULL) {
        xSemaphoreTake(s_mu, portMAX_DELAY);
    }
    snprintf(out, out_len, "%s", s_text[pad]);
    if (s_mu != NULL) {
        xSemaphoreGive(s_mu);
    }
}

esp_err_t macro_save_all(const char *const texts[PAD_COUNT], char *err, size_t err_len)
{
    macro_prog_t compiled[PAD_COUNT];
    char stored[PAD_COUNT][MACRO_TEXT_MAX];
    err[0] = '\0';

    for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
        const char *text = texts[pad] != NULL ? texts[pad] : "";
        if (strlen(text) >= MACRO_TEXT_MAX) {
            snprintf(err, err_len, "%s: too long (max %d characters)", s_labels[pad], MACRO_TEXT_MAX - 1);
            return ESP_ERR_INVALID_SIZE;
        }
        if (compile_macro(text, s_labels[pad], &compiled[pad], err, err_len) != ESP_OK) {
            return ESP_ERR_INVALID_ARG;
        }
        snprintf(stored[pad], MACRO_TEXT_MAX, "%s", text);
    }

    nvs_handle_t nvs;
    esp_err_t err_nvs = nvs_open(MACRO_NVS_NS, NVS_READWRITE, &nvs);
    if (err_nvs != ESP_OK) {
        set_err(err, err_len, "could not open storage");
        return err_nvs;
    }
    for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
        err_nvs = nvs_set_str(nvs, s_nvs_keys[pad], stored[pad]);
        if (err_nvs != ESP_OK) {
            nvs_close(nvs);
            set_err(err, err_len, "could not store macros");
            return err_nvs;
        }
    }
    err_nvs = nvs_commit(nvs);
    nvs_close(nvs);
    if (err_nvs != ESP_OK) {
        set_err(err, err_len, "could not store macros");
        return err_nvs;
    }

    xSemaphoreTake(s_mu, portMAX_DELAY);
    for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
        memcpy(s_text[pad], stored[pad], MACRO_TEXT_MAX);
        s_prog[pad] = compiled[pad];
    }
    xSemaphoreGive(s_mu);
    set_err(err, err_len, "");
    return ESP_OK;
}

static bool holdable(const macro_prog_t *prog)
{
    return prog->count == 1 && prog->steps[0].modifiers == 0 && prog->steps[0].key != 0;
}

void macro_on_press(pad_id_t pad)
{
    if (pad >= PAD_COUNT || s_busy) {
        return;
    }

    macro_prog_t prog;
    xSemaphoreTake(s_mu, portMAX_DELAY);
    prog = s_prog[pad];
    xSemaphoreGive(s_mu);
    if (prog.count == 0) {
        return;
    }

    if (holdable(&prog)) {
        if (s_held >= 0 && s_held != (int8_t)pad) {
            hid_keyboard_release();
        }
        hid_keyboard_send(0, prog.steps[0].key);
        s_held = (int8_t)pad;
        return;
    }

    if (s_held >= 0) {
        hid_keyboard_release();
        s_held = -1;
    }
    macro_job_t job = {.count = prog.count};
    memcpy(job.steps, prog.steps, sizeof(prog.steps[0]) * prog.count);
    s_busy = true;
    if (xQueueSend(s_jobs, &job, 0) != pdTRUE) {
        s_busy = false;
    }
}

void macro_on_release(pad_id_t pad)
{
    if (s_held == (int8_t)pad) {
        hid_keyboard_release();
        s_held = -1;
    }
}
