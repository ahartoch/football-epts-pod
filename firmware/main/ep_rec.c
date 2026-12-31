#include "ep_rec.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ep_gnss.h"
#include "ep_hr.h"
#include "ep_logfmt.h"
#include "ep_sensors.h"
#include "ep_storage.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define REC_DIR        EP_SD_ROOT "/EPTS"
#define BLOCKS         64            /* 256 KB = about 16 s of data while a slow card catches up */
#define SYNC_US        2000000       /* at most about 2 s is lost if power disappears */
#define GOOD_FIX_US    10000000      /* GPS must stay good this long before the green light says ready */
#define ERROR_RETRY_US 100000        /* a dead sensor must not slow the others down */
#define MIN_FREE_BYTES (600ULL * 1024 * 1024)   /* room for a full charge, about 10 h */

enum { DONE_IMU = 1, DONE_HIGHG = 2, DONE_GNSS = 4, DONE_WRITER = 8, DONE_MAG = 16, DONE_PRODUCERS = 23 };

static const char *TAG = "EPTS_REC";
static uint8_t *s_pool, *s_cur;
static QueueHandle_t s_free, s_full;     /* of uint8_t *; NULL in s_full tells the writer to finish */
static SemaphoreHandle_t s_lock;
static EventGroupHandle_t s_done;
static esp_timer_handle_t s_highg_timer;
static int s_fd = -1;
static uint32_t s_seq;
static atomic_bool s_run, s_failed;
static atomic_uint s_dropped, s_bus_errors, s_overruns, s_overflows, s_bad_ck;
static _Atomic int64_t s_fix_us;          /* last time GPS was ready; 0 = not yet */

ep_rec_state_t ep_rec_state(void) { return s_fd < 0 ? EP_REC_OFF : (s_failed ? EP_REC_FAILED : EP_REC_RUNNING); }
bool ep_rec_has_fix(void) { return s_fix_us != 0 && esp_timer_get_time() - s_fix_us < 1000000; }

static void add(uint8_t type, int64_t t, const void *a, size_t al, const void *b, size_t bl) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_cur && !ept_block_add(s_cur, type, t, a, al, b, bl)) {
        ept_block_finish(s_cur, s_seq++);
        xQueueSend(s_full, &s_cur, 0);      /* queue is as long as the pool, so it always fits */
        s_cur = NULL;
    }
    if (s_cur == NULL) {
        if (xQueueReceive(s_free, &s_cur, 0) == pdTRUE) {
            ept_block_begin(s_cur);
            ept_block_add(s_cur, type, t, a, al, b, bl);
        } else {
            s_cur = NULL;
            s_dropped++;
        }
    }
    xSemaphoreGive(s_lock);
}

static void imu_task(void *arg) {
    static ep_imu_frame_t f[EP_IMU_FIFO_MAX];
    ep_imu_fifo_flush();      /* drop what piled up while the card was being opened */
    TickType_t wake = xTaskGetTickCount();
    while (s_run) {
        size_t n = 0, left = 0;
        int16_t temp = 0;
        bool overflow = false;
        const esp_err_t err = ep_imu_fifo_read(f, &n, &left, &temp, &overflow);
        const int64_t t = esp_timer_get_time() - (int64_t)left * (1000000 / EP_IMU_HZ);
        if (err != ESP_OK) s_bus_errors++;
        if (overflow) s_overflows++;
        if (n) add(EPT_REC_IMU, t, &temp, sizeof(temp), f, n * sizeof(f[0]));
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(20));
    }
    /* Stop: keep the frames that arrived after the last 20 ms read. Eight reads empty a full FIFO. */
    for (int i = 0; i < 8; i++) {
        size_t n = 0, left = 0;
        int16_t temp = 0;
        bool overflow = false;
        if (ep_imu_fifo_read(f, &n, &left, &temp, &overflow) != ESP_OK) break;
        if (overflow) s_overflows++;
        if (n) add(EPT_REC_IMU, esp_timer_get_time() - (int64_t)left * (1000000 / EP_IMU_HZ), &temp, sizeof(temp), f, n * sizeof(f[0]));
        if (left == 0) break;
    }
    xEventGroupSetBits(s_done, DONE_IMU);
    vTaskDelete(NULL);
}

static void highg_tick(void *task) { xTaskNotifyGive((TaskHandle_t)task); }

/* U12 has no FIFO and no interrupt line on this board, so it is polled a little faster than it samples. */
static void highg_task(void *arg) {
    int16_t buf[20][3];
    size_t n = 0;
    int64_t first = 0, last = 0, highg_retry = 0;
    while (s_run) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        bool fresh = false, overrun = false;
        const bool ok = esp_timer_get_time() >= highg_retry && ep_highg_poll(buf[n], &fresh, &overrun) == ESP_OK;
        const int64_t t = esp_timer_get_time();
        if (!ok && t >= highg_retry) {
            s_bus_errors++;
            highg_retry = t + ERROR_RETRY_US;
        }
        if (ok && fresh) {
            if (overrun) s_overruns++;
            if (n == 0) first = t;
            last = t;
            if (++n == 20) {
                const uint32_t span = (uint32_t)(t - first);
                add(EPT_REC_HIGHG, t, &span, sizeof(span), buf, sizeof(buf));
                n = 0;
            }
        }
    }
    if (n) {   /* the last incomplete group would otherwise be dropped */
        const uint32_t span = n > 1 ? (uint32_t)(last - first) : 0;
        add(EPT_REC_HIGHG, last, &span, sizeof(span), buf, n * sizeof(buf[0]));
    }
    xEventGroupSetBits(s_done, DONE_HIGHG);
    vTaskDelete(NULL);
}

/* Magnetometer on its own task so a 100 Hz I2C read cannot delay the 1 kHz high-g poll. */
static void mag_task(void *arg) {
    TickType_t wake = xTaskGetTickCount();
    int64_t retry = 0;
    while (s_run) {
        const int64_t t = esp_timer_get_time();
        if (t >= retry) {
            int16_t m[3];
            esp_err_t err = ep_mag_read(m);
            if (err == ESP_ERR_NOT_FINISHED) {
                vTaskDelay(pdMS_TO_TICKS(2));
                err = ep_mag_read(m);
            }
            if (err == ESP_OK) add(EPT_REC_MAG, esp_timer_get_time(), m, sizeof(m), NULL, 0);
            else if (err != ESP_ERR_NOT_FINISHED) {
                s_bus_errors++;
                retry = t + ERROR_RETRY_US;
            }
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000 / EP_MAG_HZ));
    }
    xEventGroupSetBits(s_done, DONE_MAG);
    vTaskDelete(NULL);
}

static void gnss_task(void *arg) {
    bool ready = ep_gnss_start() == ESP_OK;
    bool configured = false;
    int64_t last_pvt = esp_timer_get_time(), good_since = 0;
    while (s_run && ready) {
        if (!configured) {
            configured = ep_gnss_configure();
            last_pvt = esp_timer_get_time();
            if (!configured) vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        ep_ubx_parser_t *m;
        if (ep_gnss_next(&m, 20)) {
            const int64_t t = esp_timer_get_time();
            const bool nav = m->cls == UBX_CLASS_NAV, mon = m->cls == UBX_CLASS_MON;
            if (nav && m->id == UBX_NAV_PVT && m->len == UBX_NAV_PVT_LEN) {
                add(EPT_REC_PVT, t, m->payload, m->len, NULL, 0);
                if (!ep_pvt_good(m->payload)) good_since = 0;
                else if (good_since == 0 || t - last_pvt > 1000000) good_since = t;
                if (good_since != 0 && t - good_since >= GOOD_FIX_US) s_fix_us = t;
                last_pvt = t;
            } else if (nav && m->id == UBX_NAV_DOP && m->len == UBX_NAV_DOP_LEN) {
                add(EPT_REC_DOP, t, m->payload, m->len, NULL, 0);
            } else if (nav && m->id == UBX_NAV_SAT) {
                add(EPT_REC_SAT, t, m->payload, m->len, NULL, 0);
            } else if (mon && m->id == UBX_MON_RF) {
                add(EPT_REC_RF, t, m->payload, m->len, NULL, 0);
            } else if (mon && m->id == UBX_MON_VER) {
                add(EPT_REC_GNSSVER, t, m->payload, m->len, NULL, 0);
            }
            s_bad_ck = m->bad_checksums;
        }
        ep_pps_t p;
        while (ep_gnss_next_pps(&p)) add(EPT_REC_PPS, p.t_us, &p.count, sizeof(p.count), NULL, 0);
        /* Silent receiver (for example a reset after a hard knock): set it up again */
        if (esp_timer_get_time() - last_pvt > 3000000) configured = false;
    }
    xEventGroupSetBits(s_done, DONE_GNSS);
    vTaskDelete(NULL);
}

static void hr_data(const uint8_t *data, size_t len) { add(EPT_REC_HR, esp_timer_get_time(), data, len, NULL, 0); }

static void writer_task(void *arg) {
    uint8_t *dma = heap_caps_malloc(EPT_BLOCK_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    int64_t synced = esp_timer_get_time();
    uint8_t *blk;
    if (dma == NULL) s_failed = true;
    while (xQueueReceive(s_full, &blk, portMAX_DELAY) == pdTRUE && blk != NULL) {
        if (!s_failed) {
            memcpy(dma, blk, EPT_BLOCK_SIZE);
            if (write(s_fd, dma, EPT_BLOCK_SIZE) != EPT_BLOCK_SIZE) {
                ESP_LOGE(TAG, "Card write failed");
                s_failed = true;
            } else if (esp_timer_get_time() - synced > SYNC_US) {
                if (fsync(s_fd) != 0) s_failed = true;
                synced = esp_timer_get_time();
            }
        }
        xQueueSend(s_free, &blk, 0);
    }
    if (fsync(s_fd) != 0) s_failed = true;
    free(dma);
    xEventGroupSetBits(s_done, DONE_WRITER);
    vTaskDelete(NULL);
}

static uint32_t next_session(void) {
    uint32_t max = 0;
    DIR *d = opendir(REC_DIR);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            unsigned v;
            if (sscanf(e->d_name, "S%5u.", &v) == 1 && v > max) max = v;
        }
        closedir(d);
    }
    return max + 1;
}

static esp_err_t open_file(void) {
    uint64_t total = 0, free_bytes = 0;
    if (esp_vfs_fat_info(EP_SD_ROOT, &total, &free_bytes) != ESP_OK) return ESP_FAIL;
    if (free_bytes < MIN_FREE_BYTES) {
        ESP_LOGE(TAG, "Card almost full: copy the sessions off and delete them");
        return ESP_ERR_NO_MEM;
    }
    mkdir(REC_DIR, 0775);
    const uint32_t session = next_session();
    char path[40];
    snprintf(path, sizeof(path), REC_DIR "/S%05lu.EPT", (unsigned long)session);
    s_fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0664);   /* never overwrites a session */
    if (s_fd < 0) return ESP_FAIL;
    static ept_file_header_t h;
    ept_header_init(&h, session, esp_app_get_description()->version, ep_cal_get());
    if (write(s_fd, &h, sizeof(h)) != sizeof(h) || fsync(s_fd) != 0) return ESP_FAIL;
    ESP_LOGI(TAG, "Recording %s", path);
    return ESP_OK;
}

static bool alloc_once(void) {
    if (s_pool) return true;
    s_pool = heap_caps_malloc(BLOCKS * EPT_BLOCK_SIZE, MALLOC_CAP_SPIRAM);
    s_free = xQueueCreate(BLOCKS, sizeof(uint8_t *));
    s_full = xQueueCreate(BLOCKS + 1, sizeof(uint8_t *));
    s_lock = xSemaphoreCreateMutex();
    s_done = xEventGroupCreate();
    if (!s_pool || !s_free || !s_full || !s_lock || !s_done) return false;
    for (int i = 0; i < BLOCKS; i++) {
        uint8_t *b = s_pool + i * EPT_BLOCK_SIZE;
        xQueueSend(s_free, &b, 0);
    }
    return true;
}

esp_err_t ep_rec_start(void) {
    if (!alloc_once()) return ESP_ERR_NO_MEM;
    esp_err_t err = ep_storage_mount();
    if (err != ESP_OK) return err;
    err = open_file();
    if (err != ESP_OK) {
        if (s_fd >= 0) close(s_fd);
        s_fd = -1;
        ep_storage_unmount();
        return err;
    }
    esp_log_level_set("i2c.master", ESP_LOG_NONE);   /* errors are counted in the status records instead */
    s_seq = 0;
    s_failed = false;
    s_run = true;
    TaskHandle_t highg = NULL;
    bool ok = xTaskCreatePinnedToCore(writer_task, "writer", 6144, NULL, 5, NULL, 0) == pdPASS;
    ok = xTaskCreatePinnedToCore(imu_task, "imu", 4096, NULL, 10, NULL, 1) == pdPASS && ok;
    ok = xTaskCreatePinnedToCore(highg_task, "highg", 4096, NULL, 12, &highg, 1) == pdPASS && ok;
    ok = xTaskCreatePinnedToCore(mag_task, "mag", 3072, NULL, 9, NULL, 1) == pdPASS && ok;
    ok = xTaskCreatePinnedToCore(gnss_task, "gnss", 4096, NULL, 8, NULL, 0) == pdPASS && ok;
    ESP_ERROR_CHECK(ok ? ESP_OK : ESP_ERR_NO_MEM);
    const esp_timer_create_args_t ta = { .callback = highg_tick, .arg = highg, .name = "highg" };
    ESP_ERROR_CHECK(esp_timer_create(&ta, &s_highg_timer));
    err = ep_hr_start(hr_data);      /* optional: a missing strap or a Bluetooth fault never stops the recording */
    if (err != ESP_OK && err != ESP_ERR_NOT_FOUND) ESP_LOGE(TAG, "Heart rate unavailable: %s", esp_err_to_name(err));
    return esp_timer_start_periodic(s_highg_timer, 800);
}

void ep_rec_stop(void) {
    if (s_fd < 0) return;
    ep_hr_stop();
    esp_timer_stop(s_highg_timer);      /* before its task can end */
    s_run = false;
    xEventGroupWaitBits(s_done, DONE_PRODUCERS, pdFALSE, pdTRUE, portMAX_DELAY);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_cur) {
        ept_block_finish(s_cur, s_seq++);
        xQueueSend(s_full, &s_cur, portMAX_DELAY);
        s_cur = NULL;
    }
    xSemaphoreGive(s_lock);
    uint8_t *end = NULL;
    xQueueSend(s_full, &end, portMAX_DELAY);
    xEventGroupWaitBits(s_done, DONE_WRITER, pdFALSE, pdTRUE, portMAX_DELAY);
    close(s_fd);
    s_fd = -1;
    ep_storage_unmount();
    ESP_LOGI(TAG, "Recording closed (%lu blocks, %u records dropped)", (unsigned long)s_seq, (unsigned)s_dropped);
}

void ep_rec_status(float vsys) {
    if (s_fd < 0) return;
    const ept_status_t s = {
        .vsys_mv = vsys > 0 ? (uint16_t)(vsys * 1000.0f) : 0,
        .imu_overflows = (uint16_t)s_overflows, .highg_overruns = s_overruns, .dropped_records = s_dropped,
        .bus_errors = s_bus_errors, .gnss_bad_checksums = s_bad_ck };
    add(EPT_REC_STATUS, esp_timer_get_time(), &s, sizeof(s), NULL, 0);
}
