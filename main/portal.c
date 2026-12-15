#include "portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "macro.h"

#define TAG "portal"
#define PAGE_BYTES 8192
#define BODY_BYTES 2048
#define ESCAPE_BYTES (MACRO_TEXT_MAX * 6)

static const char *const s_fields[PAD_COUNT] = {"up", "right", "down", "left"};
static const char *const s_titles[PAD_COUNT] = {"Up", "Right", "Down", "Left"};

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static void url_decode(char *text)
{
    char *in = text;
    char *out = text;
    while (*in != '\0') {
        if (*in == '+') {
            *out++ = ' ';
            in++;
            continue;
        }
        if (*in == '%' && hex_nibble(in[1]) >= 0 && hex_nibble(in[2]) >= 0) {
            *out++ = (char)((hex_nibble(in[1]) << 4) | hex_nibble(in[2]));
            in += 3;
            continue;
        }
        *out++ = *in++;
    }
    *out = '\0';
}

static void html_escape(char *dst, size_t dst_len, const char *src)
{
    size_t used = 0;
    for (const char *p = src; *p != '\0' && used + 1 < dst_len; p++) {
        const char *rep = NULL;
        switch (*p) {
        case '&': rep = "&amp;"; break;
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '"': rep = "&quot;"; break;
        default: break;
        }
        if (rep == NULL) {
            dst[used++] = *p;
            continue;
        }
        size_t n = strlen(rep);
        if (used + n >= dst_len) {
            break;
        }
        memcpy(dst + used, rep, n);
        used += n;
    }
    dst[used] = '\0';
}

static void copy_fields(char *body, char stored[PAD_COUNT][MACRO_TEXT_MAX], const char *values[PAD_COUNT], int *overflow)
{
    *overflow = -1;
    for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
        stored[pad][0] = '\0';
        values[pad] = stored[pad];
    }
    for (char *cursor = body; cursor != NULL && *cursor != '\0';) {
        char *amp = strchr(cursor, '&');
        if (amp != NULL) {
            *amp = '\0';
        }
        char *eq = strchr(cursor, '=');
        if (eq != NULL) {
            *eq = '\0';
            url_decode(cursor);
            url_decode(eq + 1);
            for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
                if (strcmp(cursor, s_fields[pad]) != 0) {
                    continue;
                }
                if (strlen(eq + 1) >= MACRO_TEXT_MAX) {
                    *overflow = (int)pad;
                }
                snprintf(stored[pad], MACRO_TEXT_MAX, "%s", eq + 1);
                break;
            }
        }
        cursor = amp == NULL ? NULL : amp + 1;
    }
}

static esp_err_t send_page(httpd_req_t *req, const char *banner, const char *const values[PAD_COUNT])
{
    char *page = malloc(PAGE_BYTES);
    char *escaped_block = malloc((size_t)PAD_COUNT * ESCAPE_BYTES);
    if (page == NULL || escaped_block == NULL) {
        free(page);
        free(escaped_block);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
        return ESP_FAIL;
    }
    char *escaped[PAD_COUNT];
    for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
        escaped[pad] = escaped_block + (size_t)pad * ESCAPE_BYTES;
        html_escape(escaped[pad], ESCAPE_BYTES, values[pad] != NULL ? values[pad] : "");
    }

    const char *banner_class = (banner != NULL && banner[0] != '\0' && strncmp(banner, "Saved", 5) != 0) ? "err" : "ok";
    int n = snprintf(
        page, PAGE_BYTES,
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>HID Touch</title>"
        "<style>body{font-family:sans-serif;background:#111;color:#eee;margin:1.2rem}"
        "label{display:block;margin-top:1rem}input{width:100%%;box-sizing:border-box;font:1rem monospace;padding:.55rem;"
        "border-radius:8px;border:1px solid #333;background:#1c1c1c;color:#fff}"
        "button{margin-top:1.2rem;padding:.7rem 1.2rem;font-size:1rem;border:0;border-radius:8px;background:#2F6FED;color:#fff}"
        "p.note{color:#aaa;font-size:.92rem;line-height:1.45}p.ok{color:#3ddc97}p.err{color:#f56c6c}"
        "code{color:#ddd}</style></head><body>"
        "<h1>HID Touch</h1>"
        "<p class=\"note\">Wi-Fi <code>%s</code> / <code>%s</code><br>Open <code>http://%s/</code></p>"
        "<p class=\"%s\">%s</p>"
        "<form method=\"post\" action=\"/save\" autocomplete=\"off\">"
        "<label>%s<input name=\"%s\" value=\"%s\" maxlength=\"%d\" autocapitalize=\"off\" autocorrect=\"off\" spellcheck=\"false\"></label>"
        "<label>%s<input name=\"%s\" value=\"%s\" maxlength=\"%d\" autocapitalize=\"off\" autocorrect=\"off\" spellcheck=\"false\"></label>"
        "<label>%s<input name=\"%s\" value=\"%s\" maxlength=\"%d\" autocapitalize=\"off\" autocorrect=\"off\" spellcheck=\"false\"></label>"
        "<label>%s<input name=\"%s\" value=\"%s\" maxlength=\"%d\" autocapitalize=\"off\" autocorrect=\"off\" spellcheck=\"false\"></label>"
        "<button type=\"submit\">Save</button></form>"
        "<p class=\"note\">A single key such as <code>{Up}</code> stays down while your finger is on the symbol. "
        "A chord or a longer sequence taps once. Modifiers apply to the next key: "
        "<code>{Ctrl}c</code> is Ctrl+C, <code>{Ctrl}{Alt}{Del}</code> is one chord, and "
        "<code>{Ctrl}</code> alone taps Ctrl. Examples: <code>hello{Enter}</code>, <code>{Shift}{Tab}</code>, "
        "<code>{F5}</code>, <code>{NumpadEnter}</code>. Named keys include Enter, Esc, BS, Tab, Space, arrows, "
        "Del, Home, End, PgUp, PgDn, F1-F24, the numpad, CapsLock, Ctrl, Shift, Alt, and Win. "
        "Uppercase letters include Shift. A literal <code>{</code> is written <code>{{}</code>. "
        "Keys follow a US keyboard.</p>"
        "</body></html>",
        HID_AP_SSID, HID_AP_PASS, HID_AP_IP,
        banner_class, banner != NULL ? banner : "",
        s_titles[0], s_fields[0], escaped[0], MACRO_TEXT_MAX - 1,
        s_titles[1], s_fields[1], escaped[1], MACRO_TEXT_MAX - 1,
        s_titles[2], s_fields[2], escaped[2], MACRO_TEXT_MAX - 1,
        s_titles[3], s_fields[3], escaped[3], MACRO_TEXT_MAX - 1);

    esp_err_t err = ESP_OK;
    if (n < 0 || n >= PAGE_BYTES) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "page too large");
        err = ESP_FAIL;
    } else {
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        err = httpd_resp_send(req, page, n);
    }
    free(escaped_block);
    free(page);
    return err;
}

static esp_err_t root_get(httpd_req_t *req)
{
    char stored[PAD_COUNT][MACRO_TEXT_MAX];
    const char *values[PAD_COUNT];
    for (pad_id_t pad = PAD_UP; pad < PAD_COUNT; pad++) {
        macro_copy(pad, stored[pad], sizeof(stored[pad]));
        values[pad] = stored[pad];
    }
    char query[32];
    const char *banner = "";
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK && strstr(query, "saved=1") != NULL) {
        banner = "Saved.";
    }
    return send_page(req, banner, values);
}

static esp_err_t save_post(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len >= BODY_BYTES) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad form");
        return ESP_FAIL;
    }
    char *body = calloc(1, (size_t)req->content_len + 1);
    if (body == NULL) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
        return ESP_FAIL;
    }
    int received = 0;
    while (received < req->content_len) {
        int n = httpd_req_recv(req, body + received, (size_t)(req->content_len - received));
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0) {
            free(body);
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "incomplete form");
            return ESP_FAIL;
        }
        received += n;
    }

    char stored[PAD_COUNT][MACRO_TEXT_MAX];
    const char *values[PAD_COUNT];
    int overflow = -1;
    copy_fields(body, stored, values, &overflow);
    char message[96];
    if (overflow >= 0) {
        snprintf(message, sizeof(message), "%s: too long (max %d characters)", s_titles[overflow], MACRO_TEXT_MAX - 1);
        esp_err_t err = send_page(req, message, values);
        free(body);
        return err;
    }
    if (macro_save_all(values, message, sizeof(message)) != ESP_OK) {
        esp_err_t err = send_page(req, message, values);
        free(body);
        return err;
    }
    free(body);
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "/?saved=1");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t start_ap(void)
{
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init);
    if (err != ESP_OK) {
        return err;
    }
    wifi_config_t wifi = {0};
    memcpy(wifi.ap.ssid, HID_AP_SSID, sizeof(HID_AP_SSID));
    wifi.ap.ssid_len = sizeof(HID_AP_SSID) - 1;
    memcpy(wifi.ap.password, HID_AP_PASS, sizeof(HID_AP_PASS));
    wifi.ap.channel = 1;
    wifi.ap.authmode = WIFI_AUTH_WPA2_PSK;
    wifi.ap.max_connection = 4;
    wifi.ap.beacon_interval = 100;
    wifi.ap.pmf_cfg.required = false;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_AP, &wifi);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_ps(WIFI_PS_NONE);
    }
    return err;
}

esp_err_t portal_start(void)
{
    esp_err_t err = start_ap();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SoftAP failed: %s", esp_err_to_name(err));
        return err;
    }
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_open_sockets = 4;
    config.max_uri_handlers = 4;
    config.lru_purge_enable = true;
    httpd_handle_t server = NULL;
    err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "web server failed: %s", esp_err_to_name(err));
        return err;
    }
    httpd_uri_t root = {.uri = "/", .method = HTTP_GET, .handler = root_get};
    httpd_uri_t save = {.uri = "/save", .method = HTTP_POST, .handler = save_post};
    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &save);
    ESP_LOGI(TAG, "Wi-Fi \"%s\" password \"%s\"", HID_AP_SSID, HID_AP_PASS);
    ESP_LOGI(TAG, "config page http://%s/", HID_AP_IP);
    return ESP_OK;
}
