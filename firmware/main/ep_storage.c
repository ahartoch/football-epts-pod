#include "ep_storage.h"
#include "board_pins.h"
#include "driver/sdmmc_host.h"
#include "esp_check.h"
#include "esp_vfs_fat.h"

static const char *TAG = "EPTS_SD";
static sdmmc_card_t *s_card;

static sdmmc_slot_config_t slot_config(void) {
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = PIN_SD_CLK;
    slot.cmd = PIN_SD_CMD;
    slot.d0 = PIN_SD_D0;
    slot.d1 = PIN_SD_D1;
    slot.d2 = PIN_SD_D2;
    slot.d3 = PIN_SD_D3;
    slot.cd = PIN_SD_CD_N;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;   /* adds to the external 10k; also pulls up card detect */
    return slot;
}

esp_err_t ep_storage_mount(void) {
    const sdmmc_host_t host = SDMMC_HOST_DEFAULT();   /* 20 MHz: far above the 14 kB/s needed */
    const sdmmc_slot_config_t slot = slot_config();
    const esp_vfs_fat_mount_config_t mount = { .format_if_mount_failed = false, .max_files = 2 };
    return esp_vfs_fat_sdmmc_mount(EP_SD_ROOT, &host, &slot, &mount, &s_card);
}

void ep_storage_unmount(void) {
    if (s_card) esp_vfs_fat_sdcard_unmount(EP_SD_ROOT, s_card);
    s_card = NULL;
}

esp_err_t ep_storage_open_raw(sdmmc_card_t **card) {
    static sdmmc_card_t c;
    const sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    const sdmmc_slot_config_t slot = slot_config();
    ESP_RETURN_ON_ERROR(sdmmc_host_init(), TAG, "host");
    esp_err_t err = sdmmc_host_init_slot(host.slot, &slot);
    if (err == ESP_OK) err = sdmmc_card_init(&host, &c);
    if (err != ESP_OK) {
        sdmmc_host_deinit();
        return err;
    }
    *card = &c;
    return ESP_OK;
}
