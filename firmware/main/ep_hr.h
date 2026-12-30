#pragma once
/* Heart rate from any Bluetooth LE strap with the standard Heart Rate Service (Polar H9/H10, Garmin, Wahoo...).
 * Bluetooth stays completely off unless a strap has been paired over USB. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ep_cal.h"
#include "esp_err.h"

/* One raw Heart Rate Measurement (characteristic 0x2A37), called from the Bluetooth task */
typedef void (*ep_hr_data_fn)(const uint8_t *data, size_t len);

esp_err_t ep_hr_start(ep_hr_data_fn on_data);   /* ESP_ERR_NOT_FOUND = no strap paired, Bluetooth not started */
void ep_hr_stop(void);                          /* no more callbacks after this returns */
bool ep_hr_active(void);                        /* a measurement arrived in the last 5 s */

/* USB mode: HR SCAN, HR PAIR n, HR STATUS, HR FORGET. Returns false if it is not an HR command. */
bool ep_hr_handle_line(const char *line, ep_reply_fn reply);
void ep_hr_poll(ep_reply_fn reply);             /* prints the scan result when it is ready */
