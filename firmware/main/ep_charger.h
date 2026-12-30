#pragma once
/* U1 TI BQ25628 (I2C 0x6A): charge control for the Rev D board. Register facts: TI SLUSEG4C. */
#include <stdbool.h>
#include <stdint.h>
#include "driver/i2c_master.h"
#include "esp_err.h"

/* 0.8C for the 600 mAh 402560 cell: roughly 90-100 min to full from any USB port. The cell must be rated for 1C charging.
 * Do not go above 600 with this cell. */
#define EP_CHARGE_CURRENT_MA   480
/* U1's watchdog (50 s) halves the charge current and re-enables the <500 mA ILIM resistor if we stop calling. */
#define EP_CHARGER_SERVICE_MS  10000

esp_err_t ep_charger_init(i2c_master_dev_handle_t dev);
/* Reads the USB-C source's advertised current, applies input/charge limits and feeds the watchdog. */
esp_err_t ep_charger_service(void);
esp_err_t ep_charger_set_paused(bool paused);
esp_err_t ep_charger_usb_present(bool *present);
/* Only takes effect once USB is unplugged. */
esp_err_t ep_charger_enter_ship_mode(void);
/* Volts; negative when no valid reading is available. */
float ep_charger_read_vsys(void);
/* USB-C sink rule: the higher CC voltage tells what the source offers. */
int ep_charger_input_limit_ma(int cc1_mv, int cc2_mv);
