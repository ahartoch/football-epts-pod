#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define EP_IMU_HZ     400
#define EP_HIGHG_HZ   1000
#define EP_MAG_HZ     100
#define EP_GNSS_HZ    10

/* Raw counts in each chip's own axes; ep_cal.c converts them to pod axes. */
typedef struct {
    int64_t timestamp_us;
    int16_t bmi_ax, bmi_ay, bmi_az;      /* U8 BMI323 ±16g */
    int16_t bmi_gx, bmi_gy, bmi_gz;      /* U8 BMI323 ±2000 dps */
    int16_t bmi_temp;                    /* 512 LSB/°C, 0 = 23 °C, -32768 = invalid */
    int16_t mag_x, mag_y, mag_z;         /* U11 LIS2MDL 3-axis Mag */
    int16_t highg_x, highg_y, highg_z;   /* U12 H3LIS331DL ±200g High-G */
} __attribute__((packed)) epts_imu12_sample_t;

typedef struct { int16_t v[6]; } ep_imu_frame_t;   /* ax ay az gx gy gz */

esp_err_t ep_i2c_init(void);
/* Starts all three motion sensors; returns an error if any did not answer correctly. */
esp_err_t ep_sensors_init(void);
/* Gyro gain correction (three BMI323 register values, chip axes). The chip forgets it at every power-up, so set it before
 * ep_sensors_init. Later calls restart the BMI323 with the new values; wait time included. */
esp_err_t ep_gyro_use_gain(const uint8_t gain[3]);
/* Runs the chip's own sensitivity calibration; the pod must be still. The chip is always set up again afterwards:
 * with the new gain, also returned in gain[], or with the previous one if anything failed. Not while recording. */
esp_err_t ep_gyro_self_cal(uint8_t gain[3]);
/* One snapshot of all 12 axes (calibration and live view). Any sensor error is returned, never zeros. */
esp_err_t ep_sensors_read_12axis(epts_imu12_sample_t *out);

/* Recording path */
#define EP_IMU_FIFO_MAX 32
/* Reads the oldest frames, up to EP_IMU_FIFO_MAX; *left = newer frames still waiting; *overflow = it was full. */
esp_err_t ep_imu_fifo_flush(void);
esp_err_t ep_imu_fifo_read(ep_imu_frame_t *frames, size_t *count, size_t *left, int16_t *temp_raw, bool *overflow);
esp_err_t ep_highg_poll(int16_t xyz[3], bool *fresh, bool *overrun);
/* ESP_ERR_NOT_FINISHED when the magnetometer has no new sample yet; the previous values stay unread. */
esp_err_t ep_mag_read(int16_t xyz[3]);
/* Cell voltage from U2, in volts. Negative when the gauge has no valid reading. */
float ep_gauge_cell_v(void);

/* Power & GNSS safe rail control */
void ep_gnss_power_on(void);
void ep_gnss_power_off_safe(void); /* Tri-states all 5 GNSS GPIOs before U10 OFF */
