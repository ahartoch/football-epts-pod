#pragma once
/* USB mode: the microSD card appears as a drive and a serial port takes the calibration commands. */
#include "esp_err.h"
#include "ep_sensors.h"

esp_err_t ep_usb_start(bool *card_ok);
void ep_usb_poll(const epts_imu12_sample_t *latest);   /* latest may be NULL if the sensors failed */
