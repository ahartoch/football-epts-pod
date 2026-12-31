#include "ep_gnss.h"
#include "board_pins.h"
#include "driver/uart.h"
#include "ep_sensors.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define PORT       UART_NUM_1
#define RUN_BAUD   115200

static const char *TAG = "EPTS_GNSS";
static ep_ubx_parser_t s_parser;
static uint8_t s_rx[256];
static size_t s_rx_len, s_rx_pos;
static QueueHandle_t s_pps;

static void IRAM_ATTR pps_isr(void *arg) {
    static uint32_t count;
    const ep_pps_t p = { .t_us = esp_timer_get_time(), .count = ++count };
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(s_pps, &p, &woken);
    portYIELD_FROM_ISR(woken);
}

esp_err_t ep_gnss_start(void) {
    s_pps = xQueueCreate(4, sizeof(ep_pps_t));
    if (s_pps == NULL) return ESP_ERR_NO_MEM;
    ep_gnss_power_on();
    vTaskDelay(pdMS_TO_TICKS(300));
    const uart_config_t cfg = { .baud_rate = RUN_BAUD, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                                .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                                .source_clk = UART_SCLK_DEFAULT };
    ESP_RETURN_ON_ERROR(uart_driver_install(PORT, 4096, 0, 0, NULL, 0), TAG, "uart");
    ESP_RETURN_ON_ERROR(uart_param_config(PORT, &cfg), TAG, "uart config");
    ESP_RETURN_ON_ERROR(uart_set_pin(PORT, PIN_GNSS_UART_TX, PIN_GNSS_UART_RX, -1, -1), TAG, "uart pins");
    const gpio_config_t io = { .pin_bit_mask = 1ULL << PIN_GNSS_PPS, .mode = GPIO_MODE_INPUT, .intr_type = GPIO_INTR_POSEDGE };
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "pps pin");
    const esp_err_t err = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    return gpio_isr_handler_add(PIN_GNSS_PPS, pps_isr, NULL);
}

bool ep_gnss_next(ep_ubx_parser_t **msg, uint32_t wait_ms) {
    const int64_t end = esp_timer_get_time() + wait_ms * 1000LL;
    do {
        while (s_rx_pos < s_rx_len) {
            if (ep_ubx_feed(&s_parser, s_rx[s_rx_pos++])) {
                *msg = &s_parser;
                return true;
            }
        }
        const int n = uart_read_bytes(PORT, s_rx, sizeof(s_rx), pdMS_TO_TICKS(10));
        s_rx_pos = 0;
        s_rx_len = n > 0 ? (size_t)n : 0;
    } while (s_rx_len > 0 || esp_timer_get_time() < end);
    return false;
}

bool ep_gnss_next_pps(ep_pps_t *pps) {
    return xQueueReceive(s_pps, pps, 0) == pdTRUE;
}

static bool send_and_ack(const ep_ubx_cfg_t *items, size_t n) {
    uint8_t buf[160];
    const size_t len = ep_ubx_valset(buf, sizeof(buf), items, n);
    if (len == 0) return false;
    uart_write_bytes(PORT, buf, len);
    const int64_t end = esp_timer_get_time() + 500000;
    ep_ubx_parser_t *m;
    while (esp_timer_get_time() < end) {
        if (ep_gnss_next(&m, 50) && m->cls == UBX_CLASS_ACK && m->len == 2 &&
            m->payload[0] == UBX_CLASS_CFG && m->payload[1] == UBX_CFG_VALSET) return m->id == UBX_ACK_ACK;
    }
    return false;
}

bool ep_gnss_configure(void) {
    static const ep_ubx_cfg_t port[] = {
        { 0x40520001, RUN_BAUD },   /* CFG-UART1-BAUDRATE */
        { 0x10740001, 1 },          /* CFG-UART1OUTPROT-UBX */
        { 0x10740002, 0 },          /* CFG-UART1OUTPROT-NMEA off */
    };
    /* GPS + Galileo only: more constellations drop the default receiver below 10 Hz (MAX-M10S table 1) */
    static const ep_ubx_cfg_t signals[] = {
        { 0x1031001F, 1 }, { 0x10310001, 1 },                      /* GPS, L1C/A */
        { 0x10310021, 1 }, { 0x10310007, 1 },                      /* Galileo, E1 */
        { 0x10310022, 0 }, { 0x1031000D, 0 }, { 0x1031000F, 0 },   /* BeiDou */
        { 0x10310025, 0 }, { 0x10310018, 0 },                      /* GLONASS */
    };
    static const ep_ubx_cfg_t rate[] = {
        { 0x30210001, 1000 / EP_GNSS_HZ },   /* CFG-RATE-MEAS, ms */
        { 0x30210002, 1 },                   /* CFG-RATE-NAV */
        { 0x20910007, 1 },                   /* UBX-NAV-PVT on UART1 */
        { 0x20910039, 1 },                   /* UBX-NAV-DOP on UART1 */
    };
    /* 1 Hz pulse, only while locked to GNSS time. tools/ept_convert.py snaps each pulse to a whole
     * second, so a free-running pulse before the fix would shift the time of a short recording.
     * These match the receiver defaults apart from the time grid. Keys: UBX-21035062 CFG-TP. */
    static const ep_ubx_cfg_t pulse[] = {
        { 0x20050023, 1 },            /* CFG-TP-PULSE_DEF = FREQ */
        { 0x20050030, 1 },            /* CFG-TP-PULSE_LENGTH_DEF = LENGTH */
        { 0x40050024, 1 },            /* CFG-TP-FREQ_TP1, Hz, unlocked */
        { 0x40050025, 1 },            /* CFG-TP-FREQ_LOCK_TP1, Hz, locked to GNSS time */
        { 0x40050004, 0 },            /* CFG-TP-LEN_TP1, us: 0 = no pulse until locked */
        { 0x40050005, 100000 },       /* CFG-TP-LEN_LOCK_TP1, us */
        { 0x10050009, 1 },            /* CFG-TP-USE_LOCKED_TP1 */
        { 0x10050008, 1 },            /* CFG-TP-SYNC_GNSS_TP1 */
        { 0x1005000a, 1 },            /* CFG-TP-ALIGN_TO_TOW_TP1; 10 Hz divides one second */
        { 0x1005000b, 1 },            /* CFG-TP-POL_TP1, rising edge */
        { 0x2005000c, 1 },            /* CFG-TP-TIMEGRID_TP1 = GPS */
        { 0x10050007, 1 },            /* CFG-TP-TP1_ENA */
    };
    /* Speed must reach the file unsmoothed: any filtering is done later, where it can be seen and changed.
     * These are the receiver's defaults, written out so that nothing else can decide them.
     * Portable, not Pedestrian ("low acceleration assumed") or Wrist (filters out arm motion). */
    static const ep_ubx_cfg_t motion[] = {
        { 0x20110021, 0 },            /* CFG-NAVSPG-DYNMODEL = PORT */
        { 0x20250038, 0 },            /* CFG-MOT-GNSSSPEED_THRS: static hold off */
        { 0x3025003b, 0 },            /* CFG-MOT-GNSSDIST_THRS: static hold off */
        { 0x10220003, 0 },            /* CFG-ODO-OUTLPVEL: no speed low-pass */
        { 0x10220004, 0 },            /* CFG-ODO-OUTLPCOG: no heading low-pass */
        { 0x10220002, 0 },            /* CFG-ODO-USE_COG: no low-speed heading filter */
    };
    /* Evidence for judging a session afterwards */
    static const ep_ubx_cfg_t evidence[] = {
        { 0x1041000d, 1 },            /* CFG-ITFM-ENABLE: interference monitor */
        { 0x2091035a, 1 },            /* UBX-MON-RF on UART1 */
        { 0x20910016, EP_GNSS_HZ },   /* UBX-NAV-SAT on UART1, once a second */
    };
    static const int bauds[] = { RUN_BAUD, 9600, 38400 };   /* already set, datasheet default, protocol default */
    uint8_t buf[64];
    const size_t len = ep_ubx_valset(buf, sizeof(buf), port, 3);
    for (size_t i = 0; i < 3; i++) {
        uart_set_baudrate(PORT, bauds[i]);
        uart_write_bytes(PORT, buf, len);
        uart_wait_tx_done(PORT, pdMS_TO_TICKS(200));
        vTaskDelay(pdMS_TO_TICKS(100));
        uart_set_baudrate(PORT, RUN_BAUD);
        uart_flush_input(PORT);
        if (!send_and_ack(signals, 9)) continue;
        vTaskDelay(pdMS_TO_TICKS(600));      /* the receiver restarts its radio after a signal change */
        if (!send_and_ack(motion, 6) || !send_and_ack(rate, 4) || !send_and_ack(pulse, 12)) continue;
        if (!send_and_ack(evidence, 3)) ESP_LOGW(TAG, "No signal-quality messages");   /* still worth recording */
        uint8_t poll[8];
        ep_ubx_poll(poll, UBX_CLASS_MON, UBX_MON_VER);
        uart_write_bytes(PORT, poll, sizeof(poll));
        return true;
    }
    ESP_LOGW(TAG, "Receiver does not answer");
    return false;
}
