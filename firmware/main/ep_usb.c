#include "ep_usb.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ep_cal.h"
#include "ep_hr.h"
#include "ep_storage.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/rtc_cntl_reg.h"
#include "tinyusb.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"

static const char *TAG = "EPTS_USB";

static void cdc_send(const char *text, size_t len) {
    if (!tud_cdc_connected()) return;
    for (int tries = 0; len && tries < 20; tries++) {
        const size_t n = tinyusb_cdcacm_write_queue(TINYUSB_CDC_ACM_0, (const uint8_t *)text, len);
        tinyusb_cdcacm_write_flush(TINYUSB_CDC_ACM_0, 0);
        text += n;
        len -= n;
        if (len) vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void reply(const char *fmt, ...) {
    char buf[320];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) cdc_send(buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
}

/* Log lines explain why a calibration step was refused, so send ours to the serial port. Lines from the
 * USB task itself are skipped: it cannot wait for its own buffer to empty. */
static int log_to_cdc(const char *fmt, va_list ap) {
    char buf[256];
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    if (n > 0 && strcmp(pcTaskGetName(NULL), "main") == 0) cdc_send(buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
    return n;
}

/* The board has no BOOT button, so this is how a working pod is put into update mode. */
static void reboot_to_download(void) {
    reply("Restarting in download mode; run idf.py flash\r\n");
    vTaskDelay(pdMS_TO_TICKS(200));
    tinyusb_driver_uninstall();
    REG_CLR_BIT(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL);   /* back to USB-Serial-JTAG */
    REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    esp_restart();
}

esp_err_t ep_usb_start(bool *card_ok) {
    sdmmc_card_t *card = NULL;
    *card_ok = ep_storage_open_raw(&card) == ESP_OK;
    if (*card_ok) {
        const tinyusb_msc_driver_config_t drv = { .user_flags.auto_mount_off = 1 };   /* the computer owns the card */
        ESP_RETURN_ON_ERROR(tinyusb_msc_install_driver(&drv), TAG, "msc");
        const tinyusb_msc_storage_config_t st = {
            .medium.card = card,
            .fat_fs = { .base_path = NULL, .config = { .max_files = 2 }, .do_not_format = true },
            .mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB,
        };
        tinyusb_msc_storage_handle_t h;
        ESP_RETURN_ON_ERROR(tinyusb_msc_new_storage_sdmmc(&st, &h), TAG, "msc storage");
    }
    const tinyusb_config_t cfg = TINYUSB_DEFAULT_CONFIG();
    ESP_RETURN_ON_ERROR(tinyusb_driver_install(&cfg), TAG, "usb");
    const tinyusb_config_cdcacm_t acm = { .cdc_port = TINYUSB_CDC_ACM_0 };
    ESP_RETURN_ON_ERROR(tinyusb_cdcacm_init(&acm), TAG, "cdc");
    esp_log_set_vprintf(log_to_cdc);
    return ESP_OK;
}

void ep_usb_poll(const epts_imu12_sample_t *latest) {
    static char line[64];
    static size_t len;
    static bool too_long;
    uint8_t rx[32];
    size_t n = 0;
    ep_hr_poll(reply);
    if (tinyusb_cdcacm_read(TINYUSB_CDC_ACM_0, rx, sizeof(rx), &n) != ESP_OK) return;
    for (size_t i = 0; i < n; i++) {
        if (rx[i] != '\r' && rx[i] != '\n') {
            if (len + 1 < sizeof(line)) line[len++] = (char)rx[i];
            else too_long = true;
            continue;
        }
        line[len] = '\0';
        if (too_long) reply("Line too long\r\n");
        else if (len && strcmp(line, "BOOTLOADER") == 0) reboot_to_download();
        else if (len && !ep_cal_handle_line(line, latest, reply) && !ep_hr_handle_line(line, reply)) reply("Unknown command. Try CAL, HR or BOOTLOADER\r\n");
        len = 0;
        too_long = false;
    }
}
