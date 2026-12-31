#pragma once
/**
 * @file board_pins.h
 * @brief Hardware pinmap & I2C address table for Football EPTS Pod
 *        (Rev D PCB with 25 mm USB-C tongue, ESP32-S3-WROOM-1-N16R8, 12-Axis FIFA IP67).
 *
 * NOTE: GPIO35, GPIO36, GPIO37 are reserved internally for Octal PSRAM (R8).
 */

#include "driver/gpio.h"

/* --- I2C Bus (400 kHz Fast-Mode, 4.7 kOhm pull-ups R9/R10) --- */
#define PIN_I2C_SDA          GPIO_NUM_1
#define PIN_I2C_SCL          GPIO_NUM_2
#define I2C_FREQ_HZ          400000

#define I2C_ADDR_BQ25628     0x6A  /* U1: 2 A switching charger + power path + ship mode */
#define I2C_ADDR_MAX17048    0x36  /* U2: 1S LiPo Fuel Gauge */
#define I2C_ADDR_LIS2MDL     0x1E  /* U11: 3-Axis Magnetometer (9-DOF Heading) */
#define I2C_ADDR_H3LIS331DL  0x18  /* U12: ±100/200/400g High-G 3-Axis Accel */

/* --- Power, FRU Battery & IP67 Button --- */
#define PIN_PWR_BTN_N        GPIO_NUM_3   /* SW1 through D3; SW1 also drives U1 QON directly */
#define ADC_CH_CC1           ADC_CHANNEL_3 /* GPIO4: USB-C CC1 through R4 47k + 100 nF */
#define ADC_CH_CC2           ADC_CHANNEL_4 /* GPIO5: USB-C CC2 through R5 47k + 100 nF */
#define PIN_CHG_INT_N        GPIO_NUM_15  /* U1 BQ25628 /INT */
#define PIN_GAUGE_ALRT_N     GPIO_NUM_16  /* U2 MAX17048 /ALRT */

/* --- GNSS (U9 MAX-M10S + U10 TPS22917 Load Switch) --- */
#define PIN_GNSS_EN          GPIO_NUM_6   /* U10 TPS22917 ON (active HIGH) */
#define PIN_GNSS_RST_N       GPIO_NUM_7
#define PIN_GNSS_PPS         GPIO_NUM_8   /* 1 Hz GPS time pulse; position stays 10 Hz */
#define PIN_GNSS_UART_TX     GPIO_NUM_17
#define PIN_GNSS_UART_RX     GPIO_NUM_18
#define PIN_GNSS_EXTINT      GPIO_NUM_48

/* --- microSD socket (J3 Molex 104031-0811), 4-bit, 3.3 V --- */
#define PIN_SD_D2            GPIO_NUM_9
#define PIN_SD_D3            GPIO_NUM_10
#define PIN_SD_CMD           GPIO_NUM_11
#define PIN_SD_CLK           GPIO_NUM_12
#define PIN_SD_D0            GPIO_NUM_13
#define PIN_SD_D1            GPIO_NUM_14
#define PIN_SD_CD_N          GPIO_NUM_21  /* J3 card detect: input only, closes to GND */

/* --- Native USB-C (J1 GCT USB4730, Mac/Windows MSC) --- */
#define PIN_USB_DN           GPIO_NUM_19
#define PIN_USB_DP           GPIO_NUM_20

/* --- 6-Axis IMU (U8 Bosch BMI323 on SPI2) --- */
/* INT1 is not connected; GPIO41 is free. Pin order follows the sensor's place on the front beside the card socket. */
#define PIN_IMU_SPI_MISO     GPIO_NUM_38
#define PIN_IMU_SPI_MOSI     GPIO_NUM_39
#define PIN_IMU_SPI_SCK      GPIO_NUM_40
#define PIN_IMU_SPI_CS       GPIO_NUM_42
#define PIN_IMU_INT2         GPIO_NUM_47

/* --- 3-LED IP67 Status Bar (330 Ohm R18/R19/R20, active HIGH) --- */
#define PIN_LED2_GPS_G       GPIO_NUM_43  /* Emerald Green: GPS 3D Lock */
#define PIN_LED1_PWR_R       GPIO_NUM_44  /* Red: Power ON/OFF & Charge */
#define PIN_LED3_SPARE_B     GPIO_NUM_45  /* Blue: Spare / USB Offload */

/* Compile-time guard: never allow Octal PSRAM pins (35, 36, 37) */
_Static_assert(PIN_IMU_INT2 != 35 && PIN_IMU_INT2 != 36 && PIN_IMU_INT2 != 37,
               "Octal PSRAM pin conflict on GPIO35-37!");
