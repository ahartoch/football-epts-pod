#include "ep_bmi_sc.h"
#include <math.h>
#include <stdbool.h>
#include "esp_log.h"

#define FEATURE_IO1       0x11   /* 3:0 error_status, 4 complete, 5 result OK, 12:11 state (0 = idle) */
#define FEATURE_IO2       0x12
#define FEATURE_IO_STATUS 0x14
#define ACC_CONF          0x20
#define FEATURE_CTRL      0x40
#define FEATURE_DATA_ADDR 0x41
#define FEATURE_DATA_TX   0x42
#define FEATURE_DATA_STAT 0x43   /* bit 1: ready */
#define GYR_DP_DGAIN_X    0x67   /* Y 0x69, Z 0x6B */
#define CMD               0x7E
#define EXT_GYR_SC_SELECT 0x26
#define MAX_GAIN_PERCENT  6.0f   /* twice the +/-3 % the datasheet gives before self-calibration */

static const char *TAG = "EPTS_BMI";

#define TRY(x) do { const esp_err_t e_ = (x); if (e_ != ESP_OK) return e_; } while (0)

esp_err_t ep_bmi_gyro_self_cal(const ep_bmi_io_t *io, uint8_t gain[3]) {
    uint16_t v = 0;
    /* The feature engine must be started while both sensors are off */
    TRY(io->write(FEATURE_IO2, 0x012C));
    TRY(io->write(FEATURE_IO_STATUS, 1));
    TRY(io->write(FEATURE_CTRL, 1));
    bool ok = false;
    for (int i = 0; i < 50 && !ok; i++) {
        io->delay_ms(20);
        TRY(io->read(FEATURE_IO1, &v));
        ok = (v & 0xF) == 1 || (v & 0xF) == 5;
    }
    if (!ok || ((v >> 11) & 3) != 0) {
        ESP_LOGE(TAG, "Gyro self-calibration: feature engine not ready (0x%04X)", v);
        return ESP_ERR_INVALID_RESPONSE;
    }
    TRY(io->write(ACC_CONF, 0x7028));          /* high performance, 8 g, 100 Hz: 25-200 Hz is required */
    io->delay_ms(50);
    TRY(io->read(FEATURE_DATA_STAT, &v));
    if ((v & 2) == 0) return ESP_ERR_INVALID_RESPONSE;
    /* Sensitivity only, apply the result. The offset is measured by CAL GYRO, together with its temperature. */
    TRY(io->write(FEATURE_DATA_ADDR, EXT_GYR_SC_SELECT));
    TRY(io->write(FEATURE_DATA_TX, 0x0005));
    TRY(io->write(CMD, 0x0101));

    ok = false;
    for (int i = 0; i < 50 && !ok; i++) {
        io->delay_ms(30);
        TRY(io->read(FEATURE_IO1, &v));
        const unsigned status = v & 0xF;
        if (status == 0x9) {
            ESP_LOGE(TAG, "Gyro self-calibration stopped: the pod moved");
            return ESP_ERR_INVALID_STATE;
        }
        if (status == 0xA || status == 0xC || status == 0xD) {
            ESP_LOGE(TAG, "Gyro self-calibration refused by the sensor (status 0x%X)", status);
            return ESP_ERR_INVALID_RESPONSE;
        }
        ok = (v & 0x10) && ((v >> 11) & 3) == 0;
    }
    if (!ok || !(v & 0x20)) {
        ESP_LOGE(TAG, "Gyro self-calibration %s (0x%04X)", ok ? "failed" : "did not finish", v);
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint8_t g[3];
    for (int i = 0; i < 3; i++) {
        TRY(io->read((uint8_t)(GYR_DP_DGAIN_X + 2 * i), &v));
        g[i] = v & 0x7F;
        if (fabsf(ep_bmi_gain_percent(g[i])) > MAX_GAIN_PERCENT) {
            ESP_LOGE(TAG, "Gyro self-calibration: axis %d correction %.1f %% is not believable", i, ep_bmi_gain_percent(g[i]));
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    for (int i = 0; i < 3; i++) gain[i] = g[i];
    ESP_LOGI(TAG, "Gyro gain correction [%.2f, %.2f, %.2f] %% (chip axes)", ep_bmi_gain_percent(g[0]), ep_bmi_gain_percent(g[1]), ep_bmi_gain_percent(g[2]));
    return ESP_OK;
}
