/**
 * Two modes, chosen by the USB cable:
 *   no USB  -> RECORD: everything goes to the microSD card until SW1 is held for 3 s or the battery is low.
 *   USB in  -> TRANSFER: the card is a USB drive, the battery charges, and the serial port takes CAL commands.
 * Plugging in while recording closes the file and restarts in transfer mode. Unplugging switches the pod off.
 */
#include "board_pins.h"
#include "driver/gpio.h"
#include "ep_cal.h"
#include "ep_charger.h"
#include "ep_hr.h"
#include "ep_rec.h"
#include "ep_sensors.h"
#include "ep_usb.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LOW_BATTERY_V  3.2f     /* before the cell's own cut-off, so the file closes properly */

static const char *TAG = "EPTS_MAIN";

static void io_init(void) {
    const gpio_num_t leds[] = { PIN_LED1_PWR_R, PIN_LED2_GPS_G, PIN_LED3_SPARE_B };
    for (size_t i = 0; i < 3; i++) {
        gpio_reset_pin(leds[i]);
        gpio_set_direction(leds[i], GPIO_MODE_OUTPUT);
        gpio_set_level(leds[i], 0);
    }
    gpio_reset_pin(PIN_PWR_BTN_N);
    gpio_set_direction(PIN_PWR_BTN_N, GPIO_MODE_INPUT);
    gpio_set_pull_mode(PIN_PWR_BTN_N, GPIO_FLOATING);   /* external 100k R17 */
}

static bool usb_present(void) {
    static bool last, known;
    bool now;
    if (ep_charger_usb_present(&now) == ESP_OK) {
        last = now;
        known = true;
    }
    return known && last;   /* a failed first read must not look like a missing cable */
}

static void service_charger(uint32_t tick) {
    if (tick % (EP_CHARGER_SERVICE_MS / 10) == 0 && ep_charger_service() != ESP_OK) ESP_LOGW(TAG, "Charger not responding");
}

static void power_off(const char *reason) {
    ESP_LOGW(TAG, "Power off: %s", reason);
    ep_rec_stop();
    ep_gnss_power_off_safe();
    gpio_set_level(PIN_LED1_PWR_R, 0);
    gpio_set_level(PIN_LED2_GPS_G, 0);
    gpio_set_level(PIN_LED3_SPARE_B, 0);
    while (1) {
        ep_charger_enter_ship_mode();          /* cuts the power within 25 ms unless USB is connected */
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (usb_present()) esp_restart();      /* plugged in meanwhile: start again in transfer mode */
    }
}

static void transfer_mode(bool sensors_ok) {
    bool card_ok = false;
    const esp_err_t err = ep_usb_start(&card_ok);
    if (err != ESP_OK) ESP_LOGE(TAG, "USB failed: %s", esp_err_to_name(err));
    uint32_t absent = 0;
    epts_imu12_sample_t s;
    TickType_t wake = xTaskGetTickCount();
    for (uint32_t tick = 0;; tick++) {
        const bool have = sensors_ok && ep_sensors_read_12axis(&s) == ESP_OK;
        if (have) {
            ep_cal_update_runtime_gyro(&s);
            ep_cal_mag_sweep_feed(&s);
        }
        if (err == ESP_OK) ep_usb_poll(have ? &s : NULL);
        service_charger(tick);
        if (tick % 10 == 0) {
            absent = usb_present() ? 0 : absent + 1;
            if (absent >= 5) power_off("USB unplugged");
        }
        /* Blue: steady = card ready, fast blink = no usable card. Red: slow blink = a motion sensor failed. */
        gpio_set_level(PIN_LED3_SPARE_B, card_ok || (tick / 10) % 2);
        gpio_set_level(PIN_LED1_PWR_R, sensors_ok || (tick / 50) % 2);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
    }
}

static float battery_v(void) {
    const float cell = ep_gauge_cell_v();
    return cell > 0.0f ? cell : ep_charger_read_vsys();
}

static void record_mode(bool sensors_ok) {
    esp_err_t err = ep_rec_start();
    if (err != ESP_OK) ESP_LOGE(TAG, "Cannot record: %s", esp_err_to_name(err));
    bool released = false;     /* the press that switched the pod on must not switch it off again */
    uint32_t held = 0, low = 0, unread = 0, failed_s = 0;
    TickType_t wake = xTaskGetTickCount();
    for (uint32_t tick = 1;; tick++) {
        const bool pressed = gpio_get_level(PIN_PWR_BTN_N) == 0;
        if (!pressed) released = true;
        held = pressed && released ? held + 1 : 0;
        if (held >= 300) power_off("button held for 3 s");

        if (tick % 50 == 0 && usb_present()) {
            ep_rec_stop();
            esp_restart();
        }
        if (tick % 100 == 0) {
            const float v = battery_v();   /* cell voltage; charger VSYS only if the gauge does not answer */
            ep_rec_status(v);
            if (v > 0.0f) {
                unread = 0;
                low = v < LOW_BATTERY_V ? low + 1 : 0;
                if (low >= 3) power_off("battery low");
            } else {
                low = 0;
                if (unread < 5 && ++unread == 5) ESP_LOGE(TAG, "No battery reading; still recording");   /* a bus fault must not end a match */
            }
            if (ep_rec_state() != EP_REC_RUNNING && ++failed_s >= 120) power_off("not recording");
        }
        service_charger(tick);

        const bool ok = ep_rec_state() == EP_REC_RUNNING;
        /* Short flashes instead of steady light save about 8 mA over a session.
         * Red: flash every 2 s = on; slow blink = a motion sensor failed or the battery
         * cannot be read; whatever still works is recorded.
         * Green: flash every 2 s = GPS good for 10 s, slow blink = wait.
         * Blue: flash every 2 s = heart-rate strap connected, fast blink = NOT recording (card missing, full or failed). */
        const uint32_t phase = tick % 200;
        gpio_set_level(PIN_LED1_PWR_R, sensors_ok && unread < 5 ? phase < 6 : (tick / 50) % 2);
        gpio_set_level(PIN_LED2_GPS_G, ok && (ep_rec_has_fix() ? phase >= 20 && phase < 26 : (tick / 50) % 2));
        gpio_set_level(PIN_LED3_SPARE_B, ok ? ep_hr_active() && phase >= 40 && phase < 46 : (tick / 10) % 2);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
    }
}

void app_main(void) {
    io_init();
    gpio_set_level(PIN_LED1_PWR_R, 1);
    ESP_ERROR_CHECK(ep_cal_init());
    if (!ep_cal_is_valid(EP_CAL_VALID_ALL)) ESP_LOGW(TAG, "Not fully calibrated (flags 0x%02lX)", (unsigned long)ep_cal_get()->flags);
    ESP_ERROR_CHECK(ep_i2c_init());
    ESP_ERROR_CHECK(ep_gyro_use_gain(ep_cal_get()->gyro_dgain));   /* only stored here; ep_sensors_init loads it */
    const esp_err_t sensors = ep_sensors_init();
    if (sensors != ESP_OK) ESP_LOGE(TAG, "Motion sensor problem: %s", esp_err_to_name(sensors));

    vTaskDelay(pdMS_TO_TICKS(100));
    for (int i = 0; i < 10 && !usb_present(); i++) vTaskDelay(pdMS_TO_TICKS(20));
    if (usb_present()) transfer_mode(sensors == ESP_OK);
    else record_mode(sensors == ESP_OK);
}
