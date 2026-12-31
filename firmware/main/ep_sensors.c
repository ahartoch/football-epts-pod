#include "ep_sensors.h"
#include <string.h>
#include "board_pins.h"
#include "ep_bmi_sc.h"
#include "ep_charger.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

static const char *TAG = "EPTS_SENSORS";
static i2c_master_bus_handle_t s_i2c_bus = NULL;
static i2c_master_dev_handle_t s_dev_charger = NULL;
static i2c_master_dev_handle_t s_dev_gauge = NULL;
static i2c_master_dev_handle_t s_dev_lis2mdl = NULL;
static i2c_master_dev_handle_t s_dev_h3lis = NULL;

esp_err_t ep_i2c_init(void) {
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = false, /* External 4.7k R9/R10 fitted */
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &s_i2c_bus));

    const uint8_t addrs[] = { I2C_ADDR_BQ25628, I2C_ADDR_MAX17048, I2C_ADDR_LIS2MDL, I2C_ADDR_H3LIS331DL };
    for (size_t i = 0; i < sizeof(addrs); i++) {
        esp_err_t err = i2c_master_probe(s_i2c_bus, addrs[i], 20);
        ESP_LOGI(TAG, "I2C probe 0x%02X -> %s", addrs[i], err == ESP_OK ? "OK" : "NACK");
    }

    i2c_device_config_t dev_cfg = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .scl_speed_hz = I2C_FREQ_HZ };
    dev_cfg.device_address = I2C_ADDR_BQ25628;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_i2c_bus, &dev_cfg, &s_dev_charger));
    dev_cfg.device_address = I2C_ADDR_MAX17048;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_i2c_bus, &dev_cfg, &s_dev_gauge));
    dev_cfg.device_address = I2C_ADDR_LIS2MDL;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_i2c_bus, &dev_cfg, &s_dev_lis2mdl));
    dev_cfg.device_address = I2C_ADDR_H3LIS331DL;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_i2c_bus, &dev_cfg, &s_dev_h3lis));
    esp_err_t err = ep_charger_init(s_dev_charger);
    if (err != ESP_OK) ESP_LOGW(TAG, "Charger setup failed: %s", esp_err_to_name(err));   /* hardware limits still apply */
    return ESP_OK;
}

/* ---- U8 BMI323: 16-bit registers over SPI; every read returns one dummy byte first ---- */
#define BMI_CHIP_ID       0x00
#define BMI_DATA          0x03   /* acc xyz, gyr xyz, temperature: 7 words */
#define BMI_FIFO_LEVEL    0x15
#define BMI_FIFO_DATA     0x16
#define BMI_ACC_CONF      0x20
#define BMI_GYR_CONF      0x21
#define BMI_FIFO_CONF     0x36
#define BMI_FIFO_CTRL     0x37
#define BMI_CMD           0x7E
#define BMI_GYR_DGAIN_X   0x67   /* Y 0x69, Z 0x6B */
#define BMI_FRAME_WORDS   7
#define BMI_FIFO_WORDS    1024

static spi_device_handle_t s_bmi = NULL;
static uint8_t s_gyro_gain[3];
static DMA_ATTR uint8_t s_bmi_tx[4 + EP_IMU_FIFO_MAX * BMI_FRAME_WORDS * 2];
static DMA_ATTR uint8_t s_bmi_rx[4 + EP_IMU_FIFO_MAX * BMI_FRAME_WORDS * 2];

static esp_err_t bmi_read(uint8_t reg, int16_t *words, size_t n) {
    if (s_bmi == NULL) return ESP_ERR_INVALID_STATE;
    const size_t bytes = 2 + 2 * n;
    if (bytes > sizeof(s_bmi_rx)) return ESP_ERR_INVALID_SIZE;
    memset(s_bmi_tx, 0, bytes);
    s_bmi_tx[0] = reg | 0x80;
    spi_transaction_t t = { .length = bytes * 8, .tx_buffer = s_bmi_tx, .rx_buffer = s_bmi_rx };
    const esp_err_t err = spi_device_polling_transmit(s_bmi, &t);
    if (err != ESP_OK) return err;
    for (size_t i = 0; i < n; i++) words[i] = (int16_t)(s_bmi_rx[2 + 2 * i] | (s_bmi_rx[3 + 2 * i] << 8));
    return ESP_OK;
}

static esp_err_t bmi_write(uint8_t reg, uint16_t v) {
    if (s_bmi == NULL) return ESP_ERR_INVALID_STATE;
    spi_transaction_t t = { .length = 24, .flags = SPI_TRANS_USE_TXDATA,
                            .tx_data = { reg, (uint8_t)v, (uint8_t)(v >> 8) } };
    return spi_device_polling_transmit(s_bmi, &t);
}

static esp_err_t bmi_reset(void);
static esp_err_t bmi_configure(void);

static esp_err_t bmi_init(void) {
    const spi_bus_config_t bus = {
        .mosi_io_num = PIN_IMU_SPI_MOSI,
        .miso_io_num = PIN_IMU_SPI_MISO,
        .sclk_io_num = PIN_IMU_SPI_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "SPI bus");
    const spi_device_interface_config_t dev = {
        .clock_speed_hz = 8 * 1000 * 1000, .mode = 0, .spics_io_num = PIN_IMU_SPI_CS, .queue_size = 1 };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &dev, &s_bmi), TAG, "SPI device");
    return bmi_configure();
}

static esp_err_t bmi_reset(void) {
    int16_t id = 0;
    bmi_read(BMI_CHIP_ID, &id, 1);                 /* dummy read switches the chip to SPI */
    ESP_RETURN_ON_ERROR(bmi_write(BMI_CMD, 0xDEAF), TAG, "BMI323 reset");
    vTaskDelay(pdMS_TO_TICKS(20));
    bmi_read(BMI_CHIP_ID, &id, 1);                 /* and again after the reset */
    ESP_RETURN_ON_ERROR(bmi_read(BMI_CHIP_ID, &id, 1), TAG, "BMI323 id");
    if ((id & 0xFF) != 0x43) {
        ESP_LOGE(TAG, "BMI323 not found (id 0x%04X)", (uint16_t)id);
        return ESP_ERR_NOT_FOUND;
    }
    return ESP_OK;
}

static esp_err_t bmi_configure(void) {
    ESP_RETURN_ON_ERROR(bmi_reset(), TAG, "BMI323 start");
    const uint16_t cfg[][2] = {
        { BMI_GYR_DGAIN_X,     s_gyro_gain[0] },   /* gain correction: written while the sensors are off */
        { BMI_GYR_DGAIN_X + 2, s_gyro_gain[1] },
        { BMI_GYR_DGAIN_X + 4, s_gyro_gain[2] },
        { BMI_FIFO_CONF, 0x0E00 },   /* accel + gyro + temperature; must be set before the sensors start */
        { BMI_ACC_CONF,  0x703A },   /* high performance, ±16 g, 400 Hz, 200 Hz bandwidth */
        { BMI_GYR_CONF,  0x704A },   /* high performance, ±2000 dps, 400 Hz, 200 Hz bandwidth */
    };
    for (size_t i = 0; i < sizeof(cfg) / sizeof(cfg[0]); i++) {
        ESP_RETURN_ON_ERROR(bmi_write((uint8_t)cfg[i][0], cfg[i][1]), TAG, "BMI323 write");
        int16_t back = 0;
        ESP_RETURN_ON_ERROR(bmi_read((uint8_t)cfg[i][0], &back, 1), TAG, "BMI323 read-back");
        if ((uint16_t)back != cfg[i][1]) {
            ESP_LOGE(TAG, "BMI323 reg 0x%02X is 0x%04X, expected 0x%04X", cfg[i][0], (uint16_t)back, cfg[i][1]);
            return ESP_ERR_INVALID_RESPONSE;
        }
    }
    return ESP_OK;
}

esp_err_t ep_gyro_use_gain(const uint8_t gain[3]) {
    memcpy(s_gyro_gain, gain, sizeof(s_gyro_gain));
    if (s_bmi == NULL) return ESP_OK;      /* used by ep_sensors_init */
    const esp_err_t err = bmi_configure();
    vTaskDelay(pdMS_TO_TICKS(100));        /* gyro start-up and filter settling */
    return err;
}

static esp_err_t sc_read(uint8_t reg, uint16_t *v) { return bmi_read(reg, (int16_t *)v, 1); }
static void sc_delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

esp_err_t ep_gyro_self_cal(uint8_t gain[3]) {
    static const ep_bmi_io_t io = { sc_read, bmi_write, sc_delay };
    uint8_t g[3];
    memcpy(g, s_gyro_gain, sizeof(g));
    esp_err_t err = bmi_reset();           /* also clears the old gain, as the datasheet asks */
    if (err == ESP_OK) err = ep_bmi_gyro_self_cal(&io, g);
    const esp_err_t back = ep_gyro_use_gain(g);
    if (err != ESP_OK) return err;
    if (back == ESP_OK) memcpy(gain, g, sizeof(g));
    return back;
}

/* ---- U11 and U12 on I2C ---- */
static esp_err_t i2c_reg_read(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *buf, size_t n) {
    return i2c_master_transmit_receive(dev, &reg, 1, buf, n, 10);
}

static esp_err_t i2c_reg_write(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t v) {
    const uint8_t b[2] = { reg, v };
    ESP_RETURN_ON_ERROR(i2c_master_transmit(dev, b, sizeof(b), 20), TAG, "I2C write 0x%02X", reg);
    uint8_t back = 0;
    ESP_RETURN_ON_ERROR(i2c_reg_read(dev, reg, &back, 1), TAG, "I2C read 0x%02X", reg);
    return back == v ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

static void unpack3(const uint8_t *b, int16_t out[3]) {
    for (int i = 0; i < 3; i++) out[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8));
}

static esp_err_t mag_init(void) {
    uint8_t id = 0;
    if (i2c_reg_read(s_dev_lis2mdl, 0x4F, &id, 1) != ESP_OK || id != 0x40) {
        ESP_LOGE(TAG, "LIS2MDL not found (id 0x%02X)", id);
        return ESP_ERR_NOT_FOUND;
    }
    ESP_RETURN_ON_ERROR(i2c_reg_write(s_dev_lis2mdl, 0x60, 0x8C), TAG, "LIS2MDL A");  /* temp comp, 100 Hz, continuous */
    ESP_RETURN_ON_ERROR(i2c_reg_write(s_dev_lis2mdl, 0x61, 0x02), TAG, "LIS2MDL B");  /* offset cancellation */
    return i2c_reg_write(s_dev_lis2mdl, 0x62, 0x10);                                  /* BDU: no half-updated values */
}

static esp_err_t highg_init(void) {
    uint8_t id = 0;
    if (i2c_reg_read(s_dev_h3lis, 0x0F, &id, 1) != ESP_OK || id != 0x32) {
        ESP_LOGE(TAG, "H3LIS331DL not found (id 0x%02X)", id);
        return ESP_ERR_NOT_FOUND;
    }
    ESP_RETURN_ON_ERROR(i2c_reg_write(s_dev_h3lis, 0x23, 0x90), TAG, "H3LIS 4");      /* BDU, ±200 g */
    return i2c_reg_write(s_dev_h3lis, 0x20, 0x3F);                                    /* normal mode, 1000 Hz, XYZ */
}

esp_err_t ep_sensors_init(void) {
    /* Start every sensor even if one fails, so a session still records the healthy ones */
    const esp_err_t m = mag_init(), h = highg_init(), b = bmi_init();
    return b != ESP_OK ? b : (h != ESP_OK ? h : m);
}

esp_err_t ep_mag_read(int16_t xyz[3]) {
    uint8_t status = 0;
    ESP_RETURN_ON_ERROR(i2c_reg_read(s_dev_lis2mdl, 0x67, &status, 1), TAG, "LIS2MDL status");
    if ((status & 0x08) == 0) return ESP_ERR_NOT_FINISHED;   /* Zyxda: a new X/Y/Z set is ready */
    uint8_t b[6];
    const esp_err_t err = i2c_reg_read(s_dev_lis2mdl, 0x68 | 0x80, b, sizeof(b));
    if (err == ESP_OK) unpack3(b, xyz);
    return err;
}

float ep_gauge_cell_v(void) {
    /* MAX17048 VCELL (0x02): 16-bit, 78.125 uV per count, most significant byte first */
    const uint8_t reg = 0x02;
    uint8_t r[2] = {0};
    if (s_dev_gauge == NULL || i2c_master_transmit_receive(s_dev_gauge, &reg, 1, r, sizeof(r), 20) != ESP_OK) return -1.0f;
    const uint16_t raw = (uint16_t)((r[0] << 8) | r[1]);
    const float v = raw * 78.125e-6f;
    return (v > 2.5f && v < 4.5f) ? v : -1.0f;
}

esp_err_t ep_highg_poll(int16_t xyz[3], bool *fresh, bool *overrun) {
    uint8_t b[7];   /* STATUS_REG 0x27 followed by the six data bytes */
    const esp_err_t err = i2c_reg_read(s_dev_h3lis, 0x27 | 0x80, b, sizeof(b));
    if (err != ESP_OK) return err;
    *fresh = b[0] & 0x08;
    *overrun = b[0] & 0x80;
    unpack3(b + 1, xyz);
    return ESP_OK;
}

esp_err_t ep_imu_fifo_flush(void) { return bmi_write(BMI_FIFO_CTRL, 1); }

esp_err_t ep_imu_fifo_read(ep_imu_frame_t *frames, size_t *count, size_t *left, int16_t *temp_raw, bool *overflow) {
    static int16_t w[EP_IMU_FIFO_MAX * BMI_FRAME_WORDS];
    *count = *left = 0;
    int16_t level = 0;
    ESP_RETURN_ON_ERROR(bmi_read(BMI_FIFO_LEVEL, &level, 1), TAG, "FIFO level");
    level &= 0x07FF;
    *overflow = level > BMI_FIFO_WORDS - 2 * BMI_FRAME_WORDS;
    size_t n = (size_t)level / BMI_FRAME_WORDS;
    if (n == 0) return ESP_OK;
    if (n > EP_IMU_FIFO_MAX) {
        *left = n - EP_IMU_FIFO_MAX;
        n = EP_IMU_FIFO_MAX;
    }
    ESP_RETURN_ON_ERROR(bmi_read(BMI_FIFO_DATA, w, n * BMI_FRAME_WORDS), TAG, "FIFO data");
    for (size_t i = 0; i < n; i++) {
        const int16_t *f = w + i * BMI_FRAME_WORDS;
        /* Start-up filler frames, datasheet table 18 */
        if ((f[0] == 0x7F01 && f[1] == INT16_MIN) || (f[3] == 0x7F02 && f[4] == INT16_MIN)) continue;
        memcpy(frames[(*count)++].v, f, sizeof(ep_imu_frame_t));
        *temp_raw = f[6];
    }
    return ESP_OK;
}

esp_err_t ep_sensors_read_12axis(epts_imu12_sample_t *out) {
    int16_t w[BMI_FRAME_WORDS], m[3], h[3];
    bool fresh, overrun;
    ESP_RETURN_ON_ERROR(bmi_read(BMI_DATA, w, BMI_FRAME_WORDS), TAG, "BMI323");
    out->timestamp_us = esp_timer_get_time();
    esp_err_t mag = ep_mag_read(m);
    for (int i = 0; mag == ESP_ERR_NOT_FINISHED && i < 5; i++) {
        vTaskDelay(pdMS_TO_TICKS(2));
        mag = ep_mag_read(m);
    }
    ESP_RETURN_ON_ERROR(mag, TAG, "LIS2MDL");
    ESP_RETURN_ON_ERROR(ep_highg_poll(h, &fresh, &overrun), TAG, "H3LIS331DL");
    if (w[0] == INT16_MIN || w[3] == INT16_MIN) return ESP_ERR_INVALID_STATE;   /* 0x8000 = no data yet */
    out->bmi_ax = w[0]; out->bmi_ay = w[1]; out->bmi_az = w[2];
    out->bmi_gx = w[3]; out->bmi_gy = w[4]; out->bmi_gz = w[5];
    out->bmi_temp = w[6];
    out->mag_x = m[0]; out->mag_y = m[1]; out->mag_z = m[2];
    out->highg_x = h[0]; out->highg_y = h[1]; out->highg_z = h[2];
    return ESP_OK;
}

void ep_gnss_power_on(void) {
    gpio_set_direction(PIN_GNSS_EN, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_GNSS_EN, 1);
    /* RESET_N is left undriven: the receiver pulls it up itself, and driving it before V_IO is up exceeds its limit */
}

void ep_gnss_power_off_safe(void) {
    /* CRITICAL: Tri-state all 5 GNSS I/O pins BEFORE disabling U10 TPS22917
     * to prevent back-powering MAX-M10S through its ESD protection diodes. */
    const gpio_num_t pins[] = {
        PIN_GNSS_RST_N, PIN_GNSS_PPS, PIN_GNSS_UART_TX, PIN_GNSS_UART_RX, PIN_GNSS_EXTINT
    };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        gpio_reset_pin(pins[i]);
        gpio_set_direction(pins[i], GPIO_MODE_DISABLE);
    }
    gpio_set_level(PIN_GNSS_EN, 0);
}
