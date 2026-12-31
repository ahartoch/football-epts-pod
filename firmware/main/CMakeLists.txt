idf_component_register(
    SRCS "main.c" "ep_bmi_sc.c" "ep_cal.c" "ep_charger.c" "ep_gnss.c" "ep_hr.c" "ep_logfmt.c" "ep_rec.c" "ep_sensors.c" "ep_storage.c" "ep_ubx.c" "ep_usb.c"
    INCLUDE_DIRS "."
    REQUIRES bt driver esp_adc esp_app_format esp_timer fatfs nvs_flash sdmmc esp_psram
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
