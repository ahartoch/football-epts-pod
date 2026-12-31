#pragma once
/**
 * .EPT recording format, little-endian. tools/ept_convert.py reads it.
 *
 *   512-byte file header (ept_file_header_t, CRC32 over the bytes before crc32)
 *   4096-byte blocks: 16-byte ept_block_header_t, then records, then zero padding.
 *     CRC32 covers the whole block with the crc32 field set to 0, so a cut-off or damaged block is
 *     detected and skipped without losing the rest of the file.
 *
 * All sensor values are RAW chip counts in chip axes. The calibration is stored in the header and is
 * applied by the converter, so a bad calibration never damages a recording.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ep_cal.h"

#define EPT_FILE_MAGIC    0x31545045UL  /* "EPT1" */
#define EPT_BLOCK_MAGIC   0x4B4C4245UL  /* "EBLK" */
#define EPT_VERSION       1
#define EPT_HEADER_SIZE   512
#define EPT_BLOCK_SIZE    4096
#define EPT_BLOCK_PAYLOAD (EPT_BLOCK_SIZE - 16)

enum {
    EPT_REC_IMU    = 1,  /* t = newest sample; int16 temp_raw, then n x {ax ay az gx gy gz} int16 */
    EPT_REC_HIGHG  = 2,  /* t = newest sample; uint32 span_us (first to newest), then n x {x y z} int16 */
    EPT_REC_MAG    = 3,  /* {x y z} int16 */
    EPT_REC_PVT    = 4,  /* UBX-NAV-PVT payload, 92 bytes */
    EPT_REC_DOP    = 5,  /* UBX-NAV-DOP payload, 18 bytes: pDOP, vDOP, hDOP... */
    EPT_REC_PPS    = 6,  /* t = GPS second pulse; uint32 count */
    EPT_REC_STATUS = 7,  /* ept_status_t */
    EPT_REC_HR     = 8,  /* t = arrival; raw Bluetooth Heart Rate Measurement (0x2A37), about once a second */
    EPT_REC_RF     = 9,  /* UBX-MON-RF payload: noise, gain and interference, about once a second */
    EPT_REC_SAT    = 10, /* UBX-NAV-SAT payload: signal strength of each satellite, once a second */
    EPT_REC_GNSSVER = 11, /* UBX-MON-VER payload: receiver firmware, after each receiver set-up */
};

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version, header_size;
    uint32_t block_size;
    uint32_t session;
    uint16_t imu_hz, highg_hz, mag_hz, gnss_hz;
    char firmware[24];
    uint16_t cal_size, reserved;
    epts_cal_t cal;
    uint8_t pad[EPT_HEADER_SIZE - 52 - sizeof(epts_cal_t) - 4];
    uint32_t crc32;
} ept_file_header_t;
_Static_assert(sizeof(ept_file_header_t) == EPT_HEADER_SIZE, "file header must be 512 bytes");

typedef struct __attribute__((packed)) {
    uint32_t magic, seq;
    uint16_t used, reserved;
    uint32_t crc32;
} ept_block_header_t;

typedef struct __attribute__((packed)) {
    uint8_t type, reserved;
    uint16_t len;
    int64_t t_us;
} ept_record_header_t;

typedef struct __attribute__((packed)) {
    uint16_t vsys_mv;   /* battery voltage in mV: cell from U2 when it answers, otherwise charger VSYS */
    uint16_t imu_overflows;     /* BMI323 FIFO filled up: samples lost */
    uint32_t highg_overruns;    /* H3LIS331DL sample overwritten before it was read */
    uint32_t dropped_records;   /* card too slow: no free block */
    uint32_t bus_errors;
    uint32_t gnss_bad_checksums;
} ept_status_t;

uint32_t ept_crc32(uint32_t crc, const void *data, size_t len);
void ept_header_init(ept_file_header_t *h, uint32_t session, const char *fw, const epts_cal_t *cal);
void ept_block_begin(uint8_t *block);
/* false = the record does not fit; finish this block and start another */
bool ept_block_add(uint8_t *block, uint8_t type, int64_t t_us, const void *a, size_t a_len, const void *b, size_t b_len);
void ept_block_finish(uint8_t *block, uint32_t seq);
