#include "ep_logfmt.h"
#include <string.h>

/* Standard CRC-32 (same as zlib), four bits at a time */
uint32_t ept_crc32(uint32_t crc, const void *data, size_t len) {
    static const uint32_t T[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    const uint8_t *p = data;
    crc = ~crc;
    while (len--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ T[crc & 15];
        crc = (crc >> 4) ^ T[crc & 15];
    }
    return ~crc;
}

void ept_header_init(ept_file_header_t *h, uint32_t session, const char *fw, const epts_cal_t *cal) {
    memset(h, 0, sizeof(*h));
    h->magic = EPT_FILE_MAGIC;
    h->version = EPT_VERSION;
    h->header_size = EPT_HEADER_SIZE;
    h->block_size = EPT_BLOCK_SIZE;
    h->session = session;
    h->imu_hz = EP_IMU_HZ;
    h->highg_hz = EP_HIGHG_HZ;
    h->mag_hz = EP_MAG_HZ;
    h->gnss_hz = EP_GNSS_HZ;
    strncpy(h->firmware, fw, sizeof(h->firmware) - 1);
    h->cal_size = sizeof(epts_cal_t);
    h->cal = *cal;
    h->crc32 = ept_crc32(0, h, offsetof(ept_file_header_t, crc32));
}

void ept_block_begin(uint8_t *block) {
    memset(block, 0, EPT_BLOCK_SIZE);
}

bool ept_block_add(uint8_t *block, uint8_t type, int64_t t_us, const void *a, size_t a_len, const void *b, size_t b_len) {
    ept_block_header_t *h = (ept_block_header_t *)block;
    const ept_record_header_t r = { .type = type, .len = (uint16_t)(a_len + b_len), .t_us = t_us };
    if (h->used + sizeof(r) + r.len > EPT_BLOCK_PAYLOAD) return false;
    uint8_t *p = block + sizeof(*h) + h->used;
    memcpy(p, &r, sizeof(r));
    p += sizeof(r);
    if (a_len) memcpy(p, a, a_len);
    if (b_len) memcpy(p + a_len, b, b_len);
    h->used = (uint16_t)(h->used + sizeof(r) + r.len);
    return true;
}

void ept_block_finish(uint8_t *block, uint32_t seq) {
    ept_block_header_t *h = (ept_block_header_t *)block;
    h->magic = EPT_BLOCK_MAGIC;
    h->seq = seq;
    h->crc32 = 0;
    h->crc32 = ept_crc32(0, block, EPT_BLOCK_SIZE);
}
