#pragma once
/* BMI323 gyro sensitivity self-calibration (datasheet BST-BMI323-DS000 5.8.1, 5.13, 6.2). No ESP-IDF driver dependency. */
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    esp_err_t (*read)(uint8_t reg, uint16_t *value);
    esp_err_t (*write)(uint8_t reg, uint16_t value);
    void (*delay_ms)(uint32_t ms);
} ep_bmi_io_t;

/* Call straight after a soft reset, with the chip still and both sensors off. About 0.5 s.
 * gain[] = the three 7-bit GYR_DP_DGAIN register values to write back after every reset; untouched on failure.
 * Leaves the chip in its calibration set-up: reset and configure it again afterwards. */
esp_err_t ep_bmi_gyro_self_cal(const ep_bmi_io_t *io, uint8_t gain[3]);

/* The register covers +/-12.5 % in 7 bits. Read as two's complement: chips report values such as 124 and 7. */
static inline float ep_bmi_gain_percent(uint8_t gain) { return (gain & 0x40 ? (int)(gain & 0x7F) - 128 : (int)(gain & 0x7F)) * (12.5f / 64.0f); }
