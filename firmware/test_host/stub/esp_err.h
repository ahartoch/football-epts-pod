#pragma once
typedef int esp_err_t;
enum { ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NO_MEM = 0x101, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_SIZE, ESP_ERR_NOT_FOUND,
       ESP_ERR_INVALID_RESPONSE = 0x108, ESP_ERR_NVS_NO_FREE_PAGES = 0x110d, ESP_ERR_NVS_NEW_VERSION_FOUND };
#define ESP_ERROR_CHECK(x) do { if (x) __builtin_trap(); } while (0)
static inline const char *esp_err_to_name(esp_err_t e) { return e ? "error" : "ESP_OK"; }
