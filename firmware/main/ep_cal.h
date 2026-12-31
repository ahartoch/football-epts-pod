#pragma once
/**
 * @file ep_cal.h
 * @brief NVS-backed per-unit sensor calibration, runtime gyro drift tracking,
 *        and USB calibration commands for Football EPTS Pod Rev D.
 *
 * POD AXES, looking at the LED/button face: +X right, +Y towards the LED/ESP32 end (away from USB-C),
 * +Z out of that face. The three chips are mounted differently, so raw counts are first turned into pod
 * axes (ep_cal_raw_to_pod) and everything after that is in pod axes.
 */

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "ep_sensors.h"

#define EP_CAL_MAGIC        0x45505453UL /* "EPTS" */
#define EP_CAL_VERSION      3U        /* 3: gyro gain added. 2: biases and matrices are in POD axes, not chip axes */

/* Validity bitmask in epts_cal_t.flags */
#define EP_CAL_VALID_ACCEL  (1U << 0)
#define EP_CAL_VALID_GYRO   (1U << 1)
#define EP_CAL_VALID_MAG    (1U << 2)
#define EP_CAL_VALID_HIGHG  (1U << 3)
#define EP_CAL_VALID_ALL    (EP_CAL_VALID_ACCEL | EP_CAL_VALID_GYRO | EP_CAL_VALID_MAG | EP_CAL_VALID_HIGHG)

/* Sensor raw-to-SI scale factors matching ep_sensors.c configuration:
 *   BMI323 ±16 g (16-bit):        2048.0 LSB/g
 *   BMI323 ±2000 dps (16-bit):    16.384 LSB/dps
 *   LIS2MDL (±50 gauss):          1.5 mG/LSB
 *   H3LIS331DL ±200 g (12-bit left-justified in int16): 98 mg/LSB on (raw >> 4)
 */
#define EP_BMI_ACCEL_LSB_PER_G     2048.0f
#define EP_BMI_GYRO_LSB_PER_DPS    16.384f
#define EP_LIS2MDL_MG_PER_LSB      1.5f
#define EP_H3LIS_G_PER_LSB12       0.098f

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint32_t flags;

    /* U8 BMI323 6-axis IMU */
    float accel_bias[3];       /* g, subtracted before accel_matrix */
    float accel_matrix[9];     /* row-major 3x3 scale + cross-axis alignment */
    float gyro_bias[3];        /* dps at gyro_cal_temp_c */
    float gyro_temp_slope[3];  /* dps / degC */
    float gyro_cal_temp_c;     /* degC */

    /* U11 LIS2MDL 3-axis Magnetometer */
    float mag_hard_iron[3];    /* mG, subtracted before mag_soft_iron */
    float mag_soft_iron[9];    /* row-major 3x3 soft-iron correction */

    /* U12 H3LIS331DL ±200g High-G Accelerometer */
    float highg_bias[3];       /* g */
    float highg_scale[3];      /* dimensionless gain trim vs U8 */

    /* U8 gyro gain from its self-calibration: register values in CHIP axes, loaded into the chip at start-up.
     * Recorded rotation already includes it. It is kept here so that each recording says what was applied. */
    uint8_t gyro_dgain[3], reserved2;

    uint32_t crc32;            /* CRC32 over all preceding bytes */
} epts_cal_t;

typedef struct {
    int64_t timestamp_us;
    float ax, ay, az;          /* U8 calibrated accel (g) */
    float gx, gy, gz;          /* U8 calibrated gyro (dps) */
    float mx, my, mz;          /* U11 calibrated mag (mG) */
    float hgx, hgy, hgz;       /* U12 calibrated high-g accel (g) */
} epts_imu12_cal_t;

/* Lifecycle & NVS persistence */
esp_err_t ep_cal_init(void);
esp_err_t ep_cal_save(void);
void ep_cal_reset_defaults(void);
const epts_cal_t *ep_cal_get(void);
bool ep_cal_is_valid(uint32_t required_mask);

/* Chip axes -> pod axes and units (g, dps, mG, g), no calibration applied. From each datasheet's axis
 * drawing and the Rev D placement; CAL ACCEL_SOLVE and CAL MAG_STOP check it against real readings. */
typedef struct { float acc[3], gyr[3], mag[3], hg[3], temp_c; } ep_pod_sample_t;
void ep_cal_raw_to_pod(const epts_imu12_sample_t *raw, ep_pod_sample_t *out);

void ep_cal_apply(const epts_imu12_sample_t *raw, epts_imu12_cal_t *out);
void ep_cal_update_runtime_gyro(const epts_imu12_sample_t *raw);   /* call at 100 Hz */

/* Each capture needs the pod to be still and changes nothing unless it succeeds. */
esp_err_t ep_cal_capture_gyro(uint32_t samples);                      /* gain self-calibration, then zero error */
esp_err_t ep_cal_capture_accel_face(int face_idx, uint32_t samples); /* pod axis pointing UP: 0:+X 1:-X 2:+Y 3:-Y 4:+Z 5:-Z */
esp_err_t ep_cal_solve_accel_6face(void);                            /* also solves U12 from the same six faces */
esp_err_t ep_cal_capture_highg_zero(uint32_t samples);               /* any still position; needs ACCEL first */
esp_err_t ep_cal_mag_sweep_start(void);
void ep_cal_mag_sweep_feed(const epts_imu12_sample_t *raw);          /* call at 100 Hz */
esp_err_t ep_cal_mag_sweep_finish(void);

typedef void (*ep_reply_fn)(const char *fmt, ...);
/* Runs one command line and always sends a reply. Returns false if it is not a CAL command. */
bool ep_cal_handle_line(const char *line, const epts_imu12_sample_t *latest, ep_reply_fn reply);
