#include "ep_cal.h"
#include "ep_bmi_sc.h"
#include "ep_logfmt.h"
#include <float.h>
#include <math.h>
#include <string.h>
#include "ep_charger.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#define NVS_NAMESPACE   "epts_cal"
#define NVS_KEY_BLOB    "blob_v1"

static const char *TAG = "EPTS_CAL";

static epts_cal_t s_cal;
static float s_runtime_gyro_trim[3] = {0.0f, 0.0f, 0.0f};
static uint32_t s_still_ticks = 0;

/* 6-face accelerometer tumble accumulators: 0:+X, 1:-X, 2:+Y, 3:-Y, 4:+Z, 5:-Z */
static float s_face_mean[6][3];
static uint8_t s_face_mask = 0;

static float s_face_hg[6][3];

/* Magnetometer sweep: samples are kept so the result can be checked before it is accepted */
#define MAG_SWEEP_MAX 6000   /* 60 s at 100 Hz */
typedef struct { float m[3], w[3]; uint32_t t_us; } mag_point_t;
static mag_point_t *s_mag = NULL;
static uint32_t s_mag_samples = 0;
static bool s_mag_sweeping = false;
static bool s_unsaved = false;

static uint32_t calc_crc(const epts_cal_t *c) {
    return ept_crc32(0, (const uint8_t *)c, offsetof(epts_cal_t, crc32));
}

static void set_identity_3x3(float m[9]) {
    memset(m, 0, sizeof(float) * 9);
    m[0] = 1.0f;
    m[4] = 1.0f;
    m[8] = 1.0f;
}

static void mat3_mul_vec3(const float m[9], const float v[3], float out[3]) {
    out[0] = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    out[1] = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    out[2] = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
}

void ep_cal_reset_defaults(void) {
    memset(&s_cal, 0, sizeof(s_cal));
    s_cal.magic = EP_CAL_MAGIC;
    s_cal.version = EP_CAL_VERSION;
    s_cal.flags = 0;
    set_identity_3x3(s_cal.accel_matrix);
    set_identity_3x3(s_cal.mag_soft_iron);
    s_cal.gyro_cal_temp_c = 25.0f;
    s_cal.highg_scale[0] = 1.0f;
    s_cal.highg_scale[1] = 1.0f;
    s_cal.highg_scale[2] = 1.0f;
    s_cal.crc32 = calc_crc(&s_cal);
    memset(s_runtime_gyro_trim, 0, sizeof(s_runtime_gyro_trim));
    s_still_ticks = 0;
}

esp_err_t ep_cal_init(void) {
    ep_cal_reset_defaults();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) return err;

    nvs_handle_t h;
    err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No NVS calibration found; running with identity defaults");
        return ESP_OK;
    }

    epts_cal_t loaded;
    size_t len = sizeof(loaded);
    err = nvs_get_blob(h, NVS_KEY_BLOB, &loaded, &len);
    nvs_close(h);

    if (err == ESP_OK && len == sizeof(loaded) &&
        loaded.magic == EP_CAL_MAGIC &&
        loaded.version == EP_CAL_VERSION &&
        loaded.crc32 == calc_crc(&loaded)) {
        s_cal = loaded;
        ESP_LOGI(TAG, "Loaded NVS calibration (flags=0x%02lX)", (unsigned long)s_cal.flags);
    } else {
        ESP_LOGW(TAG, "Calibration blob missing or CRC mismatch; using defaults");
    }
    return ESP_OK;
}

esp_err_t ep_cal_save(void) {
    s_cal.magic = EP_CAL_MAGIC;
    s_cal.version = EP_CAL_VERSION;
    s_cal.crc32 = calc_crc(&s_cal);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, NVS_KEY_BLOB, &s_cal, sizeof(s_cal));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err == ESP_OK) {
        s_unsaved = false;
        ESP_LOGI(TAG, "Saved calibration to NVS (flags=0x%02lX, crc=0x%08lX)",
                 (unsigned long)s_cal.flags, (unsigned long)s_cal.crc32);
    }
    return err;
}

const epts_cal_t *ep_cal_get(void) {
    return &s_cal;
}

bool ep_cal_is_valid(uint32_t required_mask) {
    return (s_cal.flags & required_mask) == required_mask;
}

void ep_cal_raw_to_pod(const epts_imu12_sample_t *r, ep_pod_sample_t *o) {
    /* U8 BMI323 is on the front, turned 90 degrees: chip x -> pod -X, y -> -Y, z -> +Z */
    o->acc[0] = -r->bmi_ax / EP_BMI_ACCEL_LSB_PER_G;
    o->acc[1] = -r->bmi_ay / EP_BMI_ACCEL_LSB_PER_G;
    o->acc[2] = r->bmi_az / EP_BMI_ACCEL_LSB_PER_G;
    o->gyr[0] = -r->bmi_gx / EP_BMI_GYRO_LSB_PER_DPS;
    o->gyr[1] = -r->bmi_gy / EP_BMI_GYRO_LSB_PER_DPS;
    o->gyr[2] = r->bmi_gz / EP_BMI_GYRO_LSB_PER_DPS;
    /* U11 LIS2MDL on the front: x -> +X, y -> -Y, z -> +Z (ST draws a left-handed set) */
    o->mag[0] = r->mag_x * EP_LIS2MDL_MG_PER_LSB;
    o->mag[1] = -r->mag_y * EP_LIS2MDL_MG_PER_LSB;
    o->mag[2] = r->mag_z * EP_LIS2MDL_MG_PER_LSB;
    /* U12 H3LIS331DL on the front: x -> -X, y -> -Y, z -> +Z */
    o->hg[0] = -(r->highg_x >> 4) * EP_H3LIS_G_PER_LSB12;
    o->hg[1] = -(r->highg_y >> 4) * EP_H3LIS_G_PER_LSB12;
    o->hg[2] = (r->highg_z >> 4) * EP_H3LIS_G_PER_LSB12;
    o->temp_c = r->bmi_temp == INT16_MIN ? NAN : r->bmi_temp / 512.0f + 23.0f;
}

static void gyro_minus_bias(const ep_pod_sample_t *p, float out[3]) {
    const float dt = isnan(p->temp_c) ? 0.0f : p->temp_c - s_cal.gyro_cal_temp_c;
    for (int i = 0; i < 3; i++) out[i] = p->gyr[i] - s_cal.gyro_bias[i] - s_cal.gyro_temp_slope[i] * dt;
}

static void accel_cal(const float in[3], float out[3]) {
    const float v[3] = { in[0] - s_cal.accel_bias[0], in[1] - s_cal.accel_bias[1], in[2] - s_cal.accel_bias[2] };
    mat3_mul_vec3(s_cal.accel_matrix, v, out);
}

void ep_cal_apply(const epts_imu12_sample_t *raw, epts_imu12_cal_t *out) {
    ep_pod_sample_t p;
    float a[3], g[3], m[3];
    ep_cal_raw_to_pod(raw, &p);
    accel_cal(p.acc, a);
    gyro_minus_bias(&p, g);
    const float mi[3] = { p.mag[0] - s_cal.mag_hard_iron[0], p.mag[1] - s_cal.mag_hard_iron[1], p.mag[2] - s_cal.mag_hard_iron[2] };
    mat3_mul_vec3(s_cal.mag_soft_iron, mi, m);
    *out = (epts_imu12_cal_t){
        .timestamp_us = raw->timestamp_us,
        .ax = a[0], .ay = a[1], .az = a[2],
        .gx = g[0] - s_runtime_gyro_trim[0], .gy = g[1] - s_runtime_gyro_trim[1], .gz = g[2] - s_runtime_gyro_trim[2],
        .mx = m[0], .my = m[1], .mz = m[2],
        .hgx = (p.hg[0] - s_cal.highg_bias[0]) * s_cal.highg_scale[0],
        .hgy = (p.hg[1] - s_cal.highg_bias[1]) * s_cal.highg_scale[1],
        .hgz = (p.hg[2] - s_cal.highg_bias[2]) * s_cal.highg_scale[2],
    };
}

void ep_cal_update_runtime_gyro(const epts_imu12_sample_t *raw) {
    /* Still = |a| within 0.05 g of 1 g and every axis under 1.5 dps, for at least 1 s */
    ep_pod_sample_t p;
    float a[3], g[3];
    ep_cal_raw_to_pod(raw, &p);
    accel_cal(p.acc, a);
    gyro_minus_bias(&p, g);
    const float mag = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (fabsf(mag - 1.0f) >= 0.05f || fabsf(g[0]) >= 1.5f || fabsf(g[1]) >= 1.5f || fabsf(g[2]) >= 1.5f) {
        s_still_ticks = 0;
        return;
    }
    if (++s_still_ticks < 100) return;
    for (int i = 0; i < 3; i++) s_runtime_gyro_trim[i] += 0.02f * (g[i] - s_runtime_gyro_trim[i]);
}

/* Average of a still pod. Fails on any sensor error or if the pod moved. */
static esp_err_t capture_still(uint32_t samples, ep_pod_sample_t *mean) {
    if (samples < 50) return ESP_ERR_INVALID_ARG;
    double sum[12] = {0}, sq[6] = {0}, temp = 0;
    for (uint32_t i = 0; i < samples; i++) {
        epts_imu12_sample_t raw;
        ep_pod_sample_t p;
        const esp_err_t err = ep_sensors_read_12axis(&raw);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Sensor read failed: %s", esp_err_to_name(err));
            return err;
        }
        ep_cal_raw_to_pod(&raw, &p);
        if (isnan(p.temp_c)) return ESP_ERR_INVALID_STATE;
        for (int k = 0; k < 3; k++) {
            sum[k] += p.acc[k];     sq[k] += (double)p.acc[k] * p.acc[k];
            sum[3 + k] += p.gyr[k]; sq[3 + k] += (double)p.gyr[k] * p.gyr[k];
            sum[6 + k] += p.mag[k];
            sum[9 + k] += p.hg[k];
        }
        temp += p.temp_c;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    for (int k = 0; k < 6; k++) {
        const double m = sum[k] / samples;
        const double sd = sqrt(fmax(0.0, sq[k] / samples - m * m));
        if (sd > (k < 3 ? 0.02 : 0.5)) {
            ESP_LOGE(TAG, "Pod moved during the capture (%s axis %d, sd %.3f)", k < 3 ? "accel" : "gyro", k % 3, sd);
            return ESP_ERR_INVALID_STATE;
        }
    }
    for (int k = 0; k < 3; k++) {
        mean->acc[k] = (float)(sum[k] / samples);
        mean->gyr[k] = (float)(sum[3 + k] / samples);
        mean->mag[k] = (float)(sum[6 + k] / samples);
        mean->hg[k] = (float)(sum[9 + k] / samples);
    }
    mean->temp_c = (float)(temp / samples);
    return ESP_OK;
}

static void mark_valid(uint32_t flag) {
    s_cal.flags |= flag;
    s_unsaved = true;
}

static esp_err_t capture_gyro_bias(uint32_t samples) {
    ep_pod_sample_t m;
    const esp_err_t err = capture_still(samples, &m);
    if (err != ESP_OK) return err;
    for (int i = 0; i < 3; i++) {
        if (fabsf(m.gyr[i]) > 10.0f) {
            ESP_LOGE(TAG, "Gyro axis %d reads %.1f dps: pod is turning or the sensor is faulty", i, m.gyr[i]);
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    memcpy(s_cal.gyro_bias, m.gyr, sizeof(s_cal.gyro_bias));
    s_cal.gyro_cal_temp_c = m.temp_c;
    memset(s_runtime_gyro_trim, 0, sizeof(s_runtime_gyro_trim));
    s_still_ticks = 0;
    mark_valid(EP_CAL_VALID_GYRO);
    ESP_LOGI(TAG, "Gyro bias [%.3f, %.3f, %.3f] dps at %.1f C", m.gyr[0], m.gyr[1], m.gyr[2], m.temp_c);
    return ESP_OK;
}

esp_err_t ep_cal_capture_gyro(uint32_t samples) {
    uint8_t gain[3];
    esp_err_t err = ep_gyro_self_cal(gain);
    if (err != ESP_OK) return err;          /* the previous gain is back in the chip */
    err = capture_gyro_bias(samples);       /* after the gain, because the gain changes it */
    if (err != ESP_OK) {
        if (ep_gyro_use_gain(s_cal.gyro_dgain) != ESP_OK) ESP_LOGE(TAG, "Could not restore the old gyro gain: restart the pod");
        return err;
    }
    memcpy(s_cal.gyro_dgain, gain, sizeof(gain));
    return ESP_OK;
}

esp_err_t ep_cal_capture_accel_face(int face, uint32_t samples) {
    if (face < 0 || face > 5) return ESP_ERR_INVALID_ARG;
    ep_pod_sample_t m;
    const esp_err_t err = capture_still(samples, &m);
    if (err != ESP_OK) return err;
    const float sign = (face & 1) ? -1.0f : 1.0f;
    for (int i = 0; i < 3; i++) {
        const bool up = i == face / 2;
        if (up ? fabsf(m.acc[i] * sign - 1.0f) > 0.15f : fabsf(m.acc[i]) > 0.2f) {
            ESP_LOGE(TAG, "Wrong side up for face %d: accel [%.2f, %.2f, %.2f] g", face, m.acc[0], m.acc[1], m.acc[2]);
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    memcpy(s_face_mean[face], m.acc, sizeof(m.acc));
    memcpy(s_face_hg[face], m.hg, sizeof(m.hg));
    s_face_mask |= (uint8_t)(1U << face);
    ESP_LOGI(TAG, "Face %d ok: [%.4f, %.4f, %.4f] g (done mask 0x%02X of 0x3F)", face, m.acc[0], m.acc[1], m.acc[2], s_face_mask);
    return ESP_OK;
}

esp_err_t ep_cal_solve_accel_6face(void) {
    if (s_face_mask != 0x3F) {
        ESP_LOGE(TAG, "Need all 6 faces first; mask 0x%02X of 0x3F", s_face_mask);
        return ESP_ERR_INVALID_STATE;
    }
    float bias[3], scale[3], hg_bias[3];
    for (int i = 0; i < 3; i++) {
        const float pos = s_face_mean[2 * i][i], neg = s_face_mean[2 * i + 1][i];
        bias[i] = 0.5f * (pos + neg);
        scale[i] = 2.0f / (pos - neg);   /* the face checks guarantee a positive span near 2 g */
        const float hp = s_face_hg[2 * i][i], hn = s_face_hg[2 * i + 1][i];
        hg_bias[i] = 0.5f * (hp + hn);
        if (hp - hn < 1.4f || hp - hn > 2.6f) {
            ESP_LOGE(TAG, "High-g axis %d changes %.2f g between faces, expected 2: wrong axis or faulty U12", i, hp - hn);
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    set_identity_3x3(s_cal.accel_matrix);
    for (int i = 0; i < 3; i++) {
        s_cal.accel_bias[i] = bias[i];
        s_cal.accel_matrix[4 * i] = scale[i];
        s_cal.highg_bias[i] = hg_bias[i];
        s_cal.highg_scale[i] = 1.0f;     /* +/-1 g is too small to trim the gain of a 200 g sensor */
    }
    s_face_mask = 0;
    mark_valid(EP_CAL_VALID_ACCEL | EP_CAL_VALID_HIGHG);
    ESP_LOGI(TAG, "Accel bias [%.4f, %.4f, %.4f] g scale [%.4f, %.4f, %.4f]; high-g bias [%.2f, %.2f, %.2f] g",
             bias[0], bias[1], bias[2], scale[0], scale[1], scale[2], hg_bias[0], hg_bias[1], hg_bias[2]);
    return ESP_OK;
}

esp_err_t ep_cal_capture_highg_zero(uint32_t samples) {
    if (!ep_cal_is_valid(EP_CAL_VALID_ACCEL)) {
        ESP_LOGE(TAG, "Calibrate ACCEL first: it is the reference for gravity");
        return ESP_ERR_INVALID_STATE;
    }
    ep_pod_sample_t m;
    const esp_err_t err = capture_still(samples, &m);
    if (err != ESP_OK) return err;
    float a[3];
    accel_cal(m.acc, a);
    for (int i = 0; i < 3; i++) s_cal.highg_bias[i] = m.hg[i] - a[i];
    mark_valid(EP_CAL_VALID_HIGHG);
    ESP_LOGI(TAG, "High-g bias [%.2f, %.2f, %.2f] g", s_cal.highg_bias[0], s_cal.highg_bias[1], s_cal.highg_bias[2]);
    return ESP_OK;
}

esp_err_t ep_cal_mag_sweep_start(void) {
    if (s_mag == NULL) s_mag = heap_caps_malloc(MAG_SWEEP_MAX * sizeof(*s_mag), MALLOC_CAP_SPIRAM);
    if (s_mag == NULL) return ESP_ERR_NO_MEM;
    s_mag_samples = 0;
    s_mag_sweeping = true;
    ep_charger_set_paused(true);   /* charge current makes its own magnetic field */
    return ESP_OK;
}

void ep_cal_mag_sweep_feed(const epts_imu12_sample_t *raw) {
    if (!s_mag_sweeping || s_mag_samples >= MAG_SWEEP_MAX) return;
    ep_pod_sample_t p;
    ep_cal_raw_to_pod(raw, &p);
    mag_point_t *d = &s_mag[s_mag_samples++];
    memcpy(d->m, p.mag, sizeof(d->m));
    gyro_minus_bias(&p, d->w);
    d->t_us = (uint32_t)raw->timestamp_us;
}

/* Solves A x = b (6x6, partial pivoting) */
static bool solve6(double A[6][7], double x[6]) {
    for (int c = 0; c < 6; c++) {
        int best = c;
        for (int r = c + 1; r < 6; r++) if (fabs(A[r][c]) > fabs(A[best][c])) best = r;
        if (fabs(A[best][c]) < 1e-9) return false;
        for (int k = 0; k < 7; k++) { const double t = A[c][k]; A[c][k] = A[best][k]; A[best][k] = t; }
        for (int r = 0; r < 6; r++) {
            if (r == c) continue;
            const double f = A[r][c] / A[c][c];
            for (int k = c; k < 7; k++) A[r][k] -= f * A[c][k];
        }
    }
    for (int i = 0; i < 6; i++) x[i] = A[i][6] / A[i][i];
    return true;
}

esp_err_t ep_cal_mag_sweep_finish(void) {
    if (!s_mag_sweeping) return ESP_ERR_INVALID_STATE;
    s_mag_sweeping = false;
    ep_charger_set_paused(false);
    const uint32_t n = s_mag_samples;
    if (n < 1800) {   /* 20 s gives at most 2000; leave room for late or skipped samples */
        ESP_LOGE(TAG, "Only %lu samples; turn the pod for at least 20 s", (unsigned long)n);
        return ESP_ERR_INVALID_STATE;
    }
    /* Median of three neighbours: removes single bad readings, which would otherwise dominate the fit. The
     * field moves only about 10 mG between samples, so real data is not affected. */
    for (int k = 0; k < 3; k++) {
        float prev = s_mag[0].m[k];
        for (uint32_t i = 1; i + 1 < n; i++) {
            const float cur = s_mag[i].m[k], next = s_mag[i + 1].m[k];
            s_mag[i].m[k] = fmaxf(fminf(prev, cur), fminf(fmaxf(prev, cur), next));
            prev = cur;
        }
    }
    /* Least-squares ellipsoid a x^2 + b y^2 + c z^2 + d x + e y + f z = 1, in units of 500 mG */
    const double U = 500.0;
    double A[6][7] = {{0}}, x[6];
    for (uint32_t i = 0; i < n; i++) {
        const double v[3] = { s_mag[i].m[0] / U, s_mag[i].m[1] / U, s_mag[i].m[2] / U };
        const double row[7] = { v[0] * v[0], v[1] * v[1], v[2] * v[2], v[0], v[1], v[2], 1.0 };
        for (int r = 0; r < 6; r++) for (int c = 0; c < 7; c++) A[r][c] += row[r] * row[c];
    }
    if (!solve6(A, x)) return ESP_ERR_INVALID_RESPONSE;
    /* If the origin lies outside the ellipsoid all quadratic terms come out negative; G handles both cases. */
    float centre[3], radius[3];
    double G = 1.0;
    for (int i = 0; i < 3; i++) {
        if (fabs(x[i]) < 1e-6) return ESP_ERR_INVALID_RESPONSE;
        centre[i] = (float)(-x[3 + i] / (2.0 * x[i]) * U);
        G += x[3 + i] * x[3 + i] / (4.0 * x[i]);
    }
    for (int i = 0; i < 3; i++) {
        const double r2 = G / x[i];
        if (!(r2 > 0.0)) {
            ESP_LOGE(TAG, "Readings do not form a sphere; turn the pod through every direction");
            return ESP_ERR_INVALID_RESPONSE;
        }
        radius[i] = (float)(sqrt(r2) * U);
        if (radius[i] < 150.0f || radius[i] > 900.0f) {   /* Earth's field is 250-650 mG */
            ESP_LOGE(TAG, "Axis %d field is %.0f mG; expected 250-650. Move away from metal", i, radius[i]);
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    const float avg = (radius[0] + radius[1] + radius[2]) / 3.0f;
    const float soft[3] = { avg / radius[0], avg / radius[1], avg / radius[2] };

    uint8_t octants = 0;
    double err2 = 0;
    for (uint32_t i = 0; i < n; i++) {
        double r2 = 0;
        int o = 0;
        for (int k = 0; k < 3; k++) {
            s_mag[i].m[k] = (s_mag[i].m[k] - centre[k]) * soft[k];   /* corrected in place */
            r2 += (double)s_mag[i].m[k] * s_mag[i].m[k];
            if (s_mag[i].m[k] > 0) o |= 1 << k;
        }
        octants |= (uint8_t)(1U << o);
        err2 += (sqrt(r2) - avg) * (sqrt(r2) - avg);
    }
    const float rms = (float)(sqrt(err2 / n) / avg);
    if (octants != 0xFF || rms > 0.06f) {
        ESP_LOGE(TAG, "Poor sweep (directions 0x%02X of 0xFF, error %.1f%%); turn through every direction, away from metal",
                 octants, rms * 100.0f);
        return ESP_ERR_INVALID_RESPONSE;
    }
    /* Axis check: as the pod turns, the field must move the way the gyro says: dm/dt = -w x m */
    double ab = 0, aa = 0, bb = 0;
    for (uint32_t i = 0; i + 5 < n; i += 5) {
        const float dt = (s_mag[i + 5].t_us - s_mag[i].t_us) * 1e-6f * 0.0174533f;
        float w[3] = {0};
        for (int j = 0; j < 5; j++) for (int k = 0; k < 3; k++) w[k] += s_mag[i + j].w[k] / 5.0f;
        const float *m = s_mag[i + 2].m;
        const float pred[3] = { -(w[1] * m[2] - w[2] * m[1]) * dt, -(w[2] * m[0] - w[0] * m[2]) * dt, -(w[0] * m[1] - w[1] * m[0]) * dt };
        for (int k = 0; k < 3; k++) {
            const double d = s_mag[i + 5].m[k] - s_mag[i].m[k];
            ab += d * pred[k]; aa += d * d; bb += (double)pred[k] * pred[k];
        }
    }
    const float agree = (float)(ab / sqrt(aa * bb + DBL_MIN));
    if (agree < 0.8f) {
        ESP_LOGE(TAG, "Magnetometer and gyro disagree (%.2f): check the axis mapping in ep_cal_raw_to_pod", agree);
        return ESP_ERR_INVALID_RESPONSE;
    }
    set_identity_3x3(s_cal.mag_soft_iron);
    for (int i = 0; i < 3; i++) {
        s_cal.mag_hard_iron[i] = centre[i];
        s_cal.mag_soft_iron[4 * i] = soft[i];
    }
    mark_valid(EP_CAL_VALID_MAG);
    ESP_LOGI(TAG, "Mag offset [%.1f, %.1f, %.1f] mG, gain [%.3f, %.3f, %.3f], field %.0f mG, error %.1f%%, gyro agreement %.2f",
             centre[0], centre[1], centre[2], soft[0], soft[1], soft[2], avg, rms * 100.0f, agree);
    return ESP_OK;
}

bool ep_cal_handle_line(const char *line, const epts_imu12_sample_t *latest, ep_reply_fn reply) {
    if (strncmp(line, "CAL", 3) != 0) return false;
    esp_err_t err = ESP_OK;
    const char *cmd = line[3] == ' ' ? line + 4 : "";
    if (strcmp(cmd, "STATUS") == 0) {
        reply("CAL flags=0x%02lX accel=%d gyro=%d mag=%d highg=%d faces=0x%02X unsaved=%d gyro_gain=%.2f,%.2f,%.2f%%\r\n", (unsigned long)s_cal.flags,
              ep_cal_is_valid(EP_CAL_VALID_ACCEL), ep_cal_is_valid(EP_CAL_VALID_GYRO),
              ep_cal_is_valid(EP_CAL_VALID_MAG), ep_cal_is_valid(EP_CAL_VALID_HIGHG), s_face_mask, s_unsaved,
              ep_bmi_gain_percent(s_cal.gyro_dgain[0]), ep_bmi_gain_percent(s_cal.gyro_dgain[1]), ep_bmi_gain_percent(s_cal.gyro_dgain[2]));
        return true;
    } else if (strcmp(cmd, "LIVE") == 0) {
        epts_imu12_cal_t c;
        if (latest == NULL) {
            err = ESP_ERR_INVALID_STATE;
        } else {
            ep_cal_apply(latest, &c);
            reply("acc %.3f %.3f %.3f g | gyro %.2f %.2f %.2f dps | mag %.0f %.0f %.0f mG | high-g %.1f %.1f %.1f g\r\n",
                  c.ax, c.ay, c.az, c.gx, c.gy, c.gz, c.mx, c.my, c.mz, c.hgx, c.hgy, c.hgz);
            return true;
        }
    } else if (strcmp(cmd, "GYRO") == 0) {
        err = ep_cal_capture_gyro(300);
    } else if (strncmp(cmd, "ACCEL_FACE ", 11) == 0 && cmd[11] >= '0' && cmd[11] <= '5' && cmd[12] == '\0') {
        err = ep_cal_capture_accel_face(cmd[11] - '0', 200);
    } else if (strcmp(cmd, "ACCEL_SOLVE") == 0) {
        err = ep_cal_solve_accel_6face();
    } else if (strcmp(cmd, "MAG_START") == 0) {
        err = ep_cal_mag_sweep_start();
        if (err == ESP_OK) reply("Turn the pod slowly through every direction for 20-60 s, then send CAL MAG_STOP\r\n");
    } else if (strcmp(cmd, "MAG_STOP") == 0) {
        err = ep_cal_mag_sweep_finish();
    } else if (strcmp(cmd, "HIGHG_ZERO") == 0) {
        err = ep_cal_capture_highg_zero(200);
    } else if (strcmp(cmd, "SAVE") == 0) {
        err = ep_cal_save();
    } else if (strcmp(cmd, "RESET") == 0) {
        ep_cal_reset_defaults();
        s_unsaved = true;
        err = ep_gyro_use_gain(s_cal.gyro_dgain);
    } else {
        reply("Commands: CAL STATUS | LIVE | GYRO | ACCEL_FACE <0..5> | ACCEL_SOLVE | MAG_START | MAG_STOP | HIGHG_ZERO | SAVE | RESET\r\n");
        return true;
    }
    reply("%s -> %s\r\n", line, err == ESP_OK ? "OK" : esp_err_to_name(err));
    return true;
}
