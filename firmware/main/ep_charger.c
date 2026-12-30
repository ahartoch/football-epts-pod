#include "ep_charger.h"
#include "board_pins.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

#define REG_ICHG      0x02  /* 16-bit, bits 10:5, 40 mA/step */
#define REG_IINDPM    0x06  /* 16-bit, bits 11:4, 20 mA/step */
#define REG_CTRL0     0x16  /* EN_CHG bit 5, WD_RST bit 2, WATCHDOG bits 1:0 */
#define REG_CTRL2     0x18  /* BATFET_DLY bit 2, BATFET_CTRL bits 1:0 */
#define REG_CTRL3     0x19  /* EN_EXTILIM bit 2 */
#define REG_NTC0      0x1A  /* TS_ISET_WARM bits 3:2 */
#define REG_STATUS1   0x1E  /* VBUS_STAT bits 2:0, 100 = powered from USB */
#define REG_ADC_CTRL  0x26  /* ADC_EN bit 7 */
#define REG_VSYS_ADC  0x32  /* 16-bit, bits 12:1, 1.99 mV/step */

_Static_assert(EP_CHARGE_CURRENT_MA >= 40 && EP_CHARGE_CURRENT_MA <= 2000 && EP_CHARGE_CURRENT_MA % 40 == 0,
               "charge current must be 40-2000 mA in 40 mA steps");

static const char *TAG = "EPTS_CHARGER";
static i2c_master_dev_handle_t s_dev;
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static int s_limit_ma;
static volatile bool s_paused;

static esp_err_t write8(uint8_t reg, uint8_t v) {
    const uint8_t b[2] = { reg, v };
    return i2c_master_transmit(s_dev, b, sizeof(b), 20);
}

/* 16-bit registers are little-endian; read back so a lost write is reported. */
static esp_err_t write16(uint8_t reg, uint16_t v) {
    const uint8_t b[3] = { reg, (uint8_t)v, (uint8_t)(v >> 8) };
    esp_err_t err = i2c_master_transmit(s_dev, b, sizeof(b), 20);
    if (err != ESP_OK) return err;
    uint8_t r[2] = {0};
    err = i2c_master_transmit_receive(s_dev, &reg, 1, r, sizeof(r), 20);
    if (err != ESP_OK) return err;
    return (uint16_t)(r[0] | (r[1] << 8)) == v ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

static int read_cc_mv(adc_channel_t ch) {
    int mv = 0;
    if (s_cali == NULL || adc_oneshot_get_calibrated_result(s_adc, s_cali, ch, &mv) != ESP_OK) return 0;
    return mv;
}

int ep_charger_input_limit_ma(int cc1_mv, int cc2_mv) {
    const int cc = cc1_mv > cc2_mv ? cc1_mv : cc2_mv;
    if (cc >= 1230 && cc <= 2180) return 3000;
    if (cc >= 660 && cc < 1230) return 1500;
    return 500;   /* default USB, USB-A cables, or anything unexpected */
}

esp_err_t ep_charger_init(i2c_master_dev_handle_t dev) {
    s_dev = dev;
    const adc_oneshot_unit_init_cfg_t unit = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit, &s_adc));
    const adc_oneshot_chan_cfg_t ch = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, ADC_CH_CC1, &ch));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, ADC_CH_CC2, &ch));
    const adc_cali_curve_fitting_config_t cal = {
        .unit_id = ADC_UNIT_1, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_cali_create_scheme_curve_fitting(&cal, &s_cali) != ESP_OK) s_cali = NULL;   /* stays at 500 mA */

    return ep_charger_service();
}

esp_err_t ep_charger_service(void) {
    const int limit = ep_charger_input_limit_ma(read_cc_mv(ADC_CH_CC1), read_cc_mv(ADC_CH_CC2));
    if (limit != s_limit_ma) ESP_LOGI(TAG, "USB source limit %d mA", limit);
    s_limit_ma = limit;

    /* Pause charging while the cell is above 45 C (default would continue to 60 C) */
    esp_err_t err = write8(REG_NTC0, 0x31);
    if (err == ESP_OK) err = write16(REG_IINDPM, (uint16_t)((limit / 20) << 4));
    if (err == ESP_OK) err = write16(REG_ICHG, (uint16_t)((EP_CHARGE_CURRENT_MA / 40) << 5));
    /* Only release the hardware <500 mA limit once the register limit is known to be in place. */
    if (err == ESP_OK) err = write8(REG_CTRL3, limit > 500 ? 0xC0 : 0xC4);
    if (err == ESP_OK) err = write8(REG_ADC_CTRL, 0xB0);      /* continuous ADC */
    if (err == ESP_OK) err = write8(REG_CTRL0, s_paused ? 0x85 : 0xA5);   /* charge on or paused, 50 s watchdog, reset it now */
    return err;
}

esp_err_t ep_charger_set_paused(bool paused) {
    s_paused = paused;
    return ep_charger_service();
}

esp_err_t ep_charger_usb_present(bool *present) {
    const uint8_t reg = REG_STATUS1;
    uint8_t v = 0;
    const esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, &v, 1, 20);
    if (err == ESP_OK) *present = (v & 0x07) == 0x04;
    return err;
}

esp_err_t ep_charger_enter_ship_mode(void) {
    return write8(REG_CTRL2, 0x02);   /* ship mode after 25 ms; SW1 or USB wakes the pod */
}

float ep_charger_read_vsys(void) {
    const uint8_t reg = REG_VSYS_ADC;
    uint8_t r[2] = {0};
    if (i2c_master_transmit_receive(s_dev, &reg, 1, r, sizeof(r), 20) != ESP_OK) return -1.0f;
    const uint16_t raw = ((r[0] | (r[1] << 8)) >> 1) & 0x0FFF;
    return raw == 0 ? -1.0f : raw * 0.00199f;
}
