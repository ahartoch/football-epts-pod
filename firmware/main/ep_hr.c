#include "ep_hr.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs.h"

#define SCAN_MS        10000
#define MAX_FOUND      24         /* a whole team may be putting straps on nearby */
#define FAST_SEARCH_MS 300000     /* search hard for 5 min, then gently: a missing strap must not drain the battery */
#define RETRY_MS       2000
#define ACTIVE_US      5000000
#define NVS_SPACE      "epts_hr"
#define NVS_KEY        "strap"

typedef struct {
    ble_addr_t addr;
    char name[30];
    int8_t rssi;
} strap_t;

static const char *TAG = "EPTS_HR";
static const ble_uuid16_t SVC = BLE_UUID16_INIT(0x180D), CHR = BLE_UUID16_INIT(0x2A37), CCCD = BLE_UUID16_INIT(0x2902);
static ep_hr_data_fn s_on_data;
static strap_t s_strap;
static uint8_t s_own_addr;
static bool s_up, s_slow;
static atomic_bool s_stop;
static _Atomic int64_t s_last_us;
static uint16_t s_svc_end, s_val, s_cccd;
static struct ble_npl_callout s_retry;

static strap_t s_found[MAX_FOUND];
static size_t s_found_n;
static atomic_int s_scan;         /* 0 idle, 1 running, 2 finished, 3 failed */

/* ---- paired strap, kept in flash ---- */

static bool load_strap(strap_t *s) {
    nvs_handle_t h;
    size_t len = sizeof(*s);
    if (nvs_open(NVS_SPACE, NVS_READONLY, &h) != ESP_OK) return false;
    const esp_err_t err = nvs_get_blob(h, NVS_KEY, s, &len);
    nvs_close(h);
    if (err != ESP_OK || len != sizeof(*s)) return false;
    s->name[sizeof(s->name) - 1] = '\0';
    return true;
}

static esp_err_t save_strap(const strap_t *s) {      /* NULL = forget */
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_SPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = s ? nvs_set_blob(h, NVS_KEY, s, sizeof(*s)) : nvs_erase_key(h, NVS_KEY);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

/* ---- recording: connect, find the measurement, subscribe ---- */

static int on_gap(struct ble_gap_event *e, void *arg);

static void retry_later(void) {
    if (!s_stop) ble_npl_callout_reset(&s_retry, ble_npl_time_ms_to_ticks32(RETRY_MS));
}

static void connect_strap(struct ble_npl_event *ev) {
    if (s_stop) return;
    const struct ble_gap_conn_params p = {
        .scan_itvl = BLE_GAP_SCAN_ITVL_MS(1000), .scan_window = BLE_GAP_SCAN_WIN_MS(s_slow ? 30 : 100),
        .itvl_min = BLE_GAP_CONN_ITVL_MS(100), .itvl_max = BLE_GAP_CONN_ITVL_MS(200),
        .latency = 0, .supervision_timeout = BLE_GAP_SUPERVISION_TIMEOUT_MS(6000),   /* the body often blocks the signal */
    };
    const int rc = ble_gap_connect(s_own_addr, &s_strap.addr, s_slow ? BLE_HS_FOREVER : FAST_SEARCH_MS, &p, on_gap, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) retry_later();
}

static void give_up(uint16_t conn, const char *step, int rc) {
    ESP_LOGW(TAG, "%s failed (%d), reconnecting", step, rc);
    if (ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM) == BLE_HS_ENOTCONN) retry_later();
}

static int on_subscribed(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg) {
    if (err->status != 0) give_up(conn, "Subscribe", err->status);
    return 0;
}

static int on_dsc(uint16_t conn, const struct ble_gatt_error *err, uint16_t chr, const struct ble_gatt_dsc *d, void *arg) {
    if (err->status == 0) {
        if (s_cccd == 0 && ble_uuid_cmp(&d->uuid.u, &CCCD.u) == 0) s_cccd = d->handle;
        return 0;
    }
    int rc = err->status;
    if (rc == BLE_HS_EDONE && s_cccd) {
        static const uint8_t on[2] = { 1, 0 };
        rc = ble_gattc_write_flat(conn, s_cccd, on, sizeof(on), on_subscribed, NULL);
        if (rc == 0) return 0;
    }
    give_up(conn, "Descriptor search", rc);
    return 0;
}

static int on_chr(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_chr *c, void *arg) {
    if (err->status == 0) {
        s_val = c->val_handle;
        return 0;
    }
    int rc = err->status;
    if (rc == BLE_HS_EDONE && s_val && s_val < s_svc_end) {
        rc = ble_gattc_disc_all_dscs(conn, s_val, s_svc_end, on_dsc, NULL);
        if (rc == 0) return 0;
    }
    give_up(conn, "Characteristic search", rc);
    return 0;
}

static int on_svc(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_svc *svc, void *arg) {
    static uint16_t start;
    if (err->status == 0) {
        start = svc->start_handle;
        s_svc_end = svc->end_handle;
        return 0;
    }
    int rc = err->status;
    if (rc == BLE_HS_EDONE && s_svc_end) {
        rc = ble_gattc_disc_chrs_by_uuid(conn, start, s_svc_end, &CHR.u, on_chr, NULL);
        if (rc == 0) return 0;
    }
    give_up(conn, "Service search", rc);
    return 0;
}

static int on_gap(struct ble_gap_event *e, void *arg) {
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status != 0) {
            if (e->connect.status == BLE_HS_ETIMEOUT) s_slow = true;
            retry_later();
            break;
        }
        s_slow = false;
        s_svc_end = s_val = s_cccd = 0;
        const int rc = ble_gattc_disc_svc_by_uuid(e->connect.conn_handle, &SVC.u, on_svc, NULL);
        if (rc != 0) give_up(e->connect.conn_handle, "Service search", rc);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        retry_later();
        break;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        uint8_t buf[64];
        uint16_t len = 0;
        if (e->notify_rx.attr_handle != s_val || s_stop) break;
        if (ble_hs_mbuf_to_flat(e->notify_rx.om, buf, sizeof(buf), &len) != 0 || len < 2) break;
        s_last_us = esp_timer_get_time();
        s_on_data(buf, len);
        break;
    }
    default:
        break;
    }
    return 0;
}

/* ---- pairing scan (USB mode) ---- */

static int on_scan(struct ble_gap_event *e, void *arg) {
    if (e->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        s_scan = 2;
        return 0;
    }
    if (e->type != BLE_GAP_EVENT_DISC) return 0;
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, e->disc.data, e->disc.length_data) != 0) return 0;
    size_t i = 0;
    while (i < s_found_n && ble_addr_cmp(&s_found[i].addr, &e->disc.addr) != 0) i++;
    if (i == s_found_n) {        /* the name can come in a second packet, so only a new entry needs the service */
        bool hr = false;
        for (int k = 0; k < f.num_uuids16; k++) hr |= ble_uuid_u16(&f.uuids16[k].u) == 0x180D;
        if (!hr || s_found_n == MAX_FOUND) return 0;
        s_found[s_found_n++] = (strap_t){ .addr = e->disc.addr, .name = "(no name)" };
    }
    s_found[i].rssi = e->disc.rssi;
    if (f.name && f.name_len) {
        const size_t n = f.name_len < sizeof(s_found[i].name) - 1 ? f.name_len : sizeof(s_found[i].name) - 1;
        for (size_t k = 0; k < n; k++) s_found[i].name[k] = f.name[k] >= 32 && f.name[k] < 127 ? (char)f.name[k] : '?';
        s_found[i].name[n] = '\0';
    }
    return 0;
}

static void start_scan(struct ble_npl_event *ev) {
    const struct ble_gap_disc_params p = { .itvl = BLE_GAP_SCAN_ITVL_MS(100), .window = BLE_GAP_SCAN_WIN_MS(50) };
    if (ble_gap_disc(s_own_addr, SCAN_MS, &p, on_scan, NULL) != 0) s_scan = 3;
}

/* ---- Bluetooth stack ---- */

static void on_sync(void) {
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &s_own_addr) != 0) {
        ESP_LOGE(TAG, "No Bluetooth address");
        if (s_scan == 1) s_scan = 3;
        return;
    }
    if (s_on_data) connect_strap(NULL);
    else if (s_scan == 1) start_scan(NULL);
}

static void host_task(void *arg) {
    nimble_port_run();                /* returns after nimble_port_stop() */
    nimble_port_freertos_deinit();
}

static esp_err_t stack_up(void) {
    const esp_err_t err = nimble_port_init();
    if (err != ESP_OK) return err;
    ble_hs_cfg.sync_cb = on_sync;
    ble_npl_callout_init(&s_retry, nimble_port_get_dflt_eventq(), connect_strap, NULL);
    nimble_port_freertos_init(host_task);
    s_up = true;
    return ESP_OK;
}

static void stack_down(void) {
    if (!s_up) return;
    s_stop = true;
    ble_npl_callout_stop(&s_retry);
    if (nimble_port_stop() == 0) nimble_port_deinit();
    s_up = false;
}

esp_err_t ep_hr_start(ep_hr_data_fn on_data) {
    if (!load_strap(&s_strap)) return ESP_ERR_NOT_FOUND;
    s_on_data = on_data;
    s_stop = false;
    s_slow = false;
    ESP_LOGI(TAG, "Looking for %s", s_strap.name);
    return stack_up();
}

void ep_hr_stop(void) { stack_down(); }

bool ep_hr_active(void) { return s_last_us != 0 && esp_timer_get_time() - s_last_us < ACTIVE_US; }

/* ---- USB commands ---- */

static void status(ep_reply_fn reply) {
    strap_t s;
    if (load_strap(&s)) reply("Paired strap: %s\r\n", s.name);
    else reply("No strap paired: heart rate is off. Wear the strap and send HR SCAN\r\n");
}

bool ep_hr_handle_line(const char *line, ep_reply_fn reply) {
    if (strncmp(line, "HR", 2) != 0 || (line[2] != ' ' && line[2] != '\0')) return false;
    const char *cmd = line[2] ? line + 3 : "";
    if (strcmp(cmd, "SCAN") == 0) {
        if (s_scan == 1) {
            reply("Already scanning\r\n");
            return true;
        }
        s_found_n = 0;
        s_scan = 1;
        if (!s_up) {
            if (stack_up() != ESP_OK) s_scan = 3;
        } else {
            start_scan(NULL);
        }
        reply("Scanning for 10 s. The strap must be worn, with damp electrodes, and not connected to a phone\r\n");
    } else if (strncmp(cmd, "PAIR ", 5) == 0) {
        char *end;
        const long n = strtol(cmd + 5, &end, 10);
        if (s_scan == 1) reply("Wait for the scan to finish\r\n");
        else if (end == cmd + 5 || *end || n < 1 || n > (long)s_found_n) reply("Send HR SCAN, then HR PAIR with a number from the list\r\n");
        else if (save_strap(&s_found[n - 1]) != ESP_OK) reply("Could not save\r\n");
        else status(reply);
    } else if (strcmp(cmd, "FORGET") == 0) {
        if (save_strap(NULL) != ESP_OK) reply("Could not save\r\n");
        else status(reply);
    } else if (strcmp(cmd, "STATUS") == 0) {
        status(reply);
    } else {
        reply("HR SCAN | HR PAIR n | HR STATUS | HR FORGET\r\n");
    }
    return true;
}

void ep_hr_poll(ep_reply_fn reply) {
    if (s_scan < 2) return;
    const bool ok = s_scan == 2;
    s_scan = 0;
    if (!ok) reply("Bluetooth scan failed\r\n");
    else if (s_found_n == 0) reply("No strap found\r\n");
    for (size_t i = 0; ok && i < s_found_n; i++) reply("%u: %s, signal %d dBm\r\n", (unsigned)(i + 1), s_found[i].name, s_found[i].rssi);
}
