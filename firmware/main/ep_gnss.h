#pragma once
/* U9 MAX-M10S: GPS + Galileo at 10 Hz, position/velocity (NAV-PVT) and HDOP/VDOP (NAV-DOP). */
#include <stdbool.h>
#include <stdint.h>
#include "ep_ubx.h"
#include "esp_err.h"

typedef struct { int64_t t_us; uint32_t count; } ep_pps_t;

esp_err_t ep_gnss_start(void);               /* powers the receiver and opens the port */
bool ep_gnss_configure(void);                /* true once the receiver has accepted every setting */
/* Waits up to wait_ms for the next complete message. */
bool ep_gnss_next(ep_ubx_parser_t **msg, uint32_t wait_ms);
bool ep_gnss_next_pps(ep_pps_t *pps);
