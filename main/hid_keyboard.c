#include "hid_keyboard.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "store/config/ble_store_config.h"

#define TAG "hid"

#define HID_APPEARANCE_KEYBOARD 0x03C1

#define HID_UUID_HID           0x1812
#define HID_UUID_INFO          0x2A4A
#define HID_UUID_REPORT_MAP    0x2A4B
#define HID_UUID_CONTROL       0x2A4C
#define HID_UUID_REPORT        0x2A4D
#define HID_UUID_PROTOCOL      0x2A4E
#define HID_UUID_REPORT_REF    0x2908
#define HID_UUID_PNP_ID        0x2A50
#define HID_UUID_MANUFACTURER  0x2A29
#define HID_UUID_MODEL         0x2A24

enum {
    ATTR_HID_INFO = 1,
    ATTR_REPORT_MAP,
    ATTR_PROTOCOL,
    ATTR_CONTROL,
    ATTR_INPUT,
    ATTR_OUTPUT,
    ATTR_INPUT_REF,
    ATTR_OUTPUT_REF,
    ATTR_MANUFACTURER,
    ATTR_MODEL,
    ATTR_PNP,
};

static const uint8_t s_hid_info[] = {
    0x11, 0x01, /* bcdHID 1.11 */
    0x00,       /* country code */
    0x02,       /* normally connectable */
};

/* Boot-compatible keyboard: modifiers, reserved, six usages. Report ID 1. */
static const uint8_t s_report_map[] = {
    0x05, 0x01, /* Usage Page (Generic Desktop) */
    0x09, 0x06, /* Usage (Keyboard) */
    0xA1, 0x01, /* Collection (Application) */
    0x85, 0x01, /*   Report ID (1) */
    0x05, 0x07, /*   Usage Page (Key Codes) */
    0x19, 0xE0, /*   Usage Minimum (224) */
    0x29, 0xE7, /*   Usage Maximum (231) */
    0x15, 0x00, /*   Logical Minimum (0) */
    0x25, 0x01, /*   Logical Maximum (1) */
    0x75, 0x01, /*   Report Size (1) */
    0x95, 0x08, /*   Report Count (8) */
    0x81, 0x02, /*   Input (Data, Var, Abs)  modifier */
    0x95, 0x01, /*   Report Count (1) */
    0x75, 0x08, /*   Report Size (8) */
    0x81, 0x01, /*   Input (Const)           reserved */
    0x95, 0x05, /*   Report Count (5) */
    0x75, 0x01, /*   Report Size (1) */
    0x05, 0x08, /*   Usage Page (LEDs) */
    0x19, 0x01, /*   Usage Minimum (Num Lock) */
    0x29, 0x05, /*   Usage Maximum (Kana) */
    0x91, 0x02, /*   Output (Data, Var, Abs) */
    0x95, 0x01, /*   Report Count (1) */
    0x75, 0x03, /*   Report Size (3) */
    0x91, 0x01, /*   Output (Const) */
    0x95, 0x06, /*   Report Count (6) */
    0x75, 0x08, /*   Report Size (8) */
    0x15, 0x00, /*   Logical Minimum (0) */
    0x25, 0x65, /*   Logical Maximum (101) */
    0x05, 0x07, /*   Usage Page (Key Codes) */
    0x19, 0x00, /*   Usage Minimum (0) */
    0x29, 0x65, /*   Usage Maximum (101) */
    0x81, 0x00, /*   Input (Data, Array) */
    0xC0,       /* End Collection */
};

/* USB Implementers Forum vendor ID for Espressif, product 0x4801, version 1.0. */
static const uint8_t s_pnp_id[] = {0x02, 0x3A, 0x30, 0x01, 0x48, 0x00, 0x01};
static const char s_manufacturer[] = "hid-touch";
static const char s_model[] = "AMOLED 1.8";

static const ble_uuid16_t s_hid_uuid = BLE_UUID16_INIT(HID_UUID_HID);

static uint16_t s_input_handle;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint8_t s_own_addr_type;
static uint8_t s_protocol_mode = 1;
static uint8_t s_output_report;
static uint8_t s_held[6];
static uint8_t s_held_count;
static volatile bool s_encrypted;
static volatile bool s_notify_enabled;
static volatile bool s_flush_pending;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static int hid_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);
static int gap_event(struct ble_gap_event *event, void *arg);

/* Provided by NimBLE's config store, declared in the examples but not the header. */
void ble_store_config_init(void);

static struct ble_gatt_dsc_def s_input_dsc[] = {
    {
        .uuid = BLE_UUID16_DECLARE(HID_UUID_REPORT_REF),
        .att_flags = BLE_ATT_F_READ,
        .access_cb = hid_access,
        .arg = (void *)ATTR_INPUT_REF,
    },
    {0},
};

static struct ble_gatt_dsc_def s_output_dsc[] = {
    {
        .uuid = BLE_UUID16_DECLARE(HID_UUID_REPORT_REF),
        .att_flags = BLE_ATT_F_READ,
        .access_cb = hid_access,
        .arg = (void *)ATTR_OUTPUT_REF,
    },
    {0},
};

static const struct ble_gatt_svc_def s_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180A),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_MANUFACTURER),
                .access_cb = hid_access,
                .arg = (void *)ATTR_MANUFACTURER,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_MODEL),
                .access_cb = hid_access,
                .arg = (void *)ATTR_MODEL,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_PNP_ID),
                .access_cb = hid_access,
                .arg = (void *)ATTR_PNP,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {0},
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(HID_UUID_HID),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_INFO),
                .access_cb = hid_access,
                .arg = (void *)ATTR_HID_INFO,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_REPORT_MAP),
                .access_cb = hid_access,
                .arg = (void *)ATTR_REPORT_MAP,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_PROTOCOL),
                .access_cb = hid_access,
                .arg = (void *)ATTR_PROTOCOL,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_REPORT),
                .access_cb = hid_access,
                .arg = (void *)ATTR_INPUT,
                .val_handle = &s_input_handle,
                .descriptors = s_input_dsc,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_REPORT),
                .access_cb = hid_access,
                .arg = (void *)ATTR_OUTPUT,
                .descriptors = s_output_dsc,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = BLE_UUID16_DECLARE(HID_UUID_CONTROL),
                .access_cb = hid_access,
                .arg = (void *)ATTR_CONTROL,
                .flags = BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {0},
        },
    },
    {0},
};

static int append_read(struct os_mbuf *om, uint16_t offset, const void *data, uint16_t len)
{
    if (offset > len) {
        return BLE_ATT_ERR_INVALID_OFFSET;
    }
    const uint8_t *bytes = data;
    int rc = os_mbuf_append(om, bytes + offset, len - offset);
    return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static void fill_report(uint8_t report[8])
{
    memset(report, 0, 8);
    portENTER_CRITICAL(&s_lock);
    uint8_t count = s_held_count;
    if (count > 6) {
        count = 6;
    }
    memcpy(&report[2], s_held, count);
    portEXIT_CRITICAL(&s_lock);
}

static void send_report(void)
{
    if (!s_encrypted || !s_notify_enabled || s_conn_handle == BLE_HS_CONN_HANDLE_NONE || s_input_handle == 0) {
        return;
    }

    uint8_t report[8];
    fill_report(report);
    struct os_mbuf *om = ble_hs_mbuf_from_flat(report, sizeof(report));
    if (om == NULL) {
        ESP_LOGW(TAG, "out of BLE buffers");
        return;
    }
    int rc = ble_gatts_notify_custom(s_conn_handle, s_input_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "key notify failed: %d", rc);
    }
}

static int hid_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    const uintptr_t id = (uintptr_t)arg;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR || ctxt->op == BLE_GATT_ACCESS_OP_READ_DSC) {
        switch (id) {
        case ATTR_HID_INFO:
            return append_read(ctxt->om, ctxt->offset, s_hid_info, sizeof(s_hid_info));
        case ATTR_REPORT_MAP:
            return append_read(ctxt->om, ctxt->offset, s_report_map, sizeof(s_report_map));
        case ATTR_PROTOCOL:
            return append_read(ctxt->om, ctxt->offset, &s_protocol_mode, 1);
        case ATTR_INPUT: {
            uint8_t report[8];
            fill_report(report);
            return append_read(ctxt->om, ctxt->offset, report, sizeof(report));
        }
        case ATTR_OUTPUT:
            return append_read(ctxt->om, ctxt->offset, &s_output_report, 1);
        case ATTR_INPUT_REF: {
            static const uint8_t ref[2] = {0x01, 0x01};
            return append_read(ctxt->om, ctxt->offset, ref, sizeof(ref));
        }
        case ATTR_OUTPUT_REF: {
            static const uint8_t ref[2] = {0x01, 0x02};
            return append_read(ctxt->om, ctxt->offset, ref, sizeof(ref));
        }
        case ATTR_MANUFACTURER:
            return append_read(ctxt->om, ctxt->offset, s_manufacturer, sizeof(s_manufacturer) - 1);
        case ATTR_MODEL:
            return append_read(ctxt->om, ctxt->offset, s_model, sizeof(s_model) - 1);
        case ATTR_PNP:
            return append_read(ctxt->om, ctxt->offset, s_pnp_id, sizeof(s_pnp_id));
        default:
            break;
        }
    }

    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint8_t value = 0;
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len < 1) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        os_mbuf_copydata(ctxt->om, 0, 1, &value);
        if (id == ATTR_PROTOCOL) {
            s_protocol_mode = value;
            return 0;
        }
        if (id == ATTR_OUTPUT) {
            s_output_report = value;
            return 0;
        }
        if (id == ATTR_CONTROL) {
            return 0;
        }
    }

    return BLE_ATT_ERR_UNLIKELY;
}

static void advertise(void)
{
    if (ble_gap_adv_active()) {
        return;
    }

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.appearance = HID_APPEARANCE_KEYBOARD;
    fields.appearance_is_present = 1;
    fields.uuids16 = &s_hid_uuid;
    fields.num_uuids16 = 1;
    fields.uuids16_is_complete = 1;
    fields.name = (const uint8_t *)HID_TOUCH_DEVICE_NAME;
    fields.name_len = sizeof(HID_TOUCH_DEVICE_NAME) - 1;
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "set adv fields failed: %d", rc);
        return;
    }

    struct ble_gap_adv_params params;
    memset(&params, 0, sizeof(params));
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    params.itvl_min = 0x30;
    params.itvl_max = 0x60;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "advertise failed: %d", rc);
    }
}

static void request_keyboard_interval(uint16_t conn_handle)
{
    struct ble_gap_upd_params params = {
        .itvl_min = 12, /* 15 ms */
        .itvl_max = 12,
        .latency = 0,
        .supervision_timeout = 100,
        .min_ce_len = 0,
        .max_ce_len = 0,
    };
    int rc = ble_gap_update_params(conn_handle, &params);
    if (rc != 0) {
        ESP_LOGD(TAG, "connection update not accepted: %d", rc);
    }
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    struct ble_gap_conn_desc desc;
    struct ble_sm_io io;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            ESP_LOGW(TAG, "connect failed: %d", event->connect.status);
            advertise();
            break;
        }
        s_conn_handle = event->connect.conn_handle;
        s_encrypted = false;
        s_notify_enabled = false;
        ESP_LOGI(TAG, "connected, handle %u", s_conn_handle);
        ble_gap_security_initiate(s_conn_handle);
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected, reason %d", event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_encrypted = false;
        s_notify_enabled = false;
        advertise();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_input_handle) {
            s_notify_enabled = event->subscribe.cur_notify;
            s_flush_pending = s_notify_enabled;
            ESP_LOGI(TAG, "keyboard reports %s", s_notify_enabled ? "enabled" : "disabled");
        }
        break;

    case BLE_GAP_EVENT_ENC_CHANGE:
        if (event->enc_change.status == 0 &&
            ble_gap_conn_find(event->enc_change.conn_handle, &desc) == 0 &&
            desc.sec_state.encrypted) {
            s_encrypted = true;
            s_flush_pending = s_notify_enabled;
            ESP_LOGI(TAG, "link encrypted");
            request_keyboard_interval(event->enc_change.conn_handle);
        } else {
            s_encrypted = false;
            ESP_LOGW(TAG, "encryption change status %d", event->enc_change.status);
        }
        break;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;

    case BLE_GAP_EVENT_PASSKEY_ACTION:
        memset(&io, 0, sizeof(io));
        io.action = event->passkey.params.action;
        if (event->passkey.params.action == BLE_SM_IOACT_NUMCMP) {
            io.numcmp_accept = 1;
            ble_sm_inject_io(event->passkey.conn_handle, &io);
        }
        break;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "mtu %u", event->mtu.value);
        break;

    case BLE_GAP_EVENT_CONN_UPDATE:
        ESP_LOGI(TAG, "connection update status %d", event->conn_update.status);
        break;

    default:
        break;
    }
    return 0;
}

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "no BLE address: %d", rc);
        return;
    }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "address type: %d", rc);
        return;
    }

    uint8_t addr[6] = {0};
    ble_hs_id_copy_addr(s_own_addr_type, addr, NULL);
    ESP_LOGI(TAG, "advertising as \"" HID_TOUCH_DEVICE_NAME "\" %02x:%02x:%02x:%02x:%02x:%02x",
             addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGE(TAG, "NimBLE reset, reason %d", reason);
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void held_add(uint8_t usage)
{
    for (uint8_t i = 0; i < s_held_count; i++) {
        if (s_held[i] == usage) {
            return;
        }
    }
    if (s_held_count >= sizeof(s_held)) {
        return;
    }
    s_held[s_held_count++] = usage;
}

static void held_remove(uint8_t usage)
{
    for (uint8_t i = 0; i < s_held_count; i++) {
        if (s_held[i] != usage) {
            continue;
        }
        s_held[i] = s_held[s_held_count - 1];
        s_held_count--;
        return;
    }
}

esp_err_t hid_keyboard_start(void)
{
    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble init failed: %s", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(s_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "gatt count failed: %d", rc);
        return ESP_FAIL;
    }
    rc = ble_gatts_add_svcs(s_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "gatt add failed: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_svc_gap_device_name_set(HID_TOUCH_DEVICE_NAME);
    if (rc != 0) {
        ESP_LOGE(TAG, "device name failed: %d", rc);
        return ESP_FAIL;
    }
    ble_svc_gap_device_appearance_set(HID_APPEARANCE_KEYBOARD);
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

bool hid_keyboard_is_connected(void)
{
    return s_encrypted;
}

void hid_keyboard_key_down(uint8_t usage)
{
    portENTER_CRITICAL(&s_lock);
    held_add(usage);
    portEXIT_CRITICAL(&s_lock);
    send_report();
}

void hid_keyboard_key_up(uint8_t usage)
{
    portENTER_CRITICAL(&s_lock);
    held_remove(usage);
    portEXIT_CRITICAL(&s_lock);
    send_report();
}

void hid_keyboard_poll(void)
{
    if (!s_flush_pending) {
        return;
    }
    s_flush_pending = false;
    send_report();
}
