#pragma once
/* J3 microSD card, 4-bit. The pod never formats or deletes anything on it. */
#include "esp_err.h"
#include "sdmmc_cmd.h"

#define EP_SD_ROOT "/sdcard"

esp_err_t ep_storage_mount(void);      /* recording: FAT file system on EP_SD_ROOT */
void ep_storage_unmount(void);
esp_err_t ep_storage_open_raw(sdmmc_card_t **card);   /* USB mode: the computer owns the file system */
