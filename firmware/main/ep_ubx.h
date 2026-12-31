#pragma once
/* u-blox M10 binary protocol: message parser and configuration builder (UBX-21035062). No ESP-IDF dependency. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UBX_CLASS_NAV    0x01
#define UBX_CLASS_ACK    0x05
#define UBX_CLASS_CFG    0x06
#define UBX_CLASS_MON    0x0A
#define UBX_NAV_PVT      0x07
#define UBX_NAV_DOP      0x04
#define UBX_NAV_SAT      0x35
#define UBX_MON_VER      0x04
#define UBX_MON_RF       0x38
#define UBX_ACK_ACK      0x01
#define UBX_CFG_VALSET   0x8A
#define UBX_NAV_PVT_LEN  92
#define UBX_NAV_DOP_LEN  18
#define UBX_MAX_PAYLOAD  776      /* UBX-NAV-SAT with 64 satellites */

typedef struct {
    uint8_t state, cls, id, ck_a, ck_b;
    uint16_t len, pos;
    uint8_t payload[UBX_MAX_PAYLOAD];
    uint32_t bad_checksums;
} ep_ubx_parser_t;

/* Feed one byte; true when cls/id/len/payload hold a complete message with a good checksum. */
bool ep_ubx_feed(ep_ubx_parser_t *p, uint8_t byte);

typedef struct { uint32_t key; uint32_t value; } ep_ubx_cfg_t;
/* Builds a UBX-CFG-VALSET (RAM layer). Returns its length, or 0 if it does not fit. */
size_t ep_ubx_valset(uint8_t *out, size_t cap, const ep_ubx_cfg_t *items, size_t count);

/* An empty message asks the receiver to send that message once. Writes 8 bytes. */
void ep_ubx_poll(uint8_t out[8], uint8_t cls, uint8_t id);

/* True when a UBX-NAV-PVT payload is good enough to start a session on. Same limits as LIMITS in
 * tools/ept_convert.py; change both together. */
#define EP_GOOD_MIN_SATS   6
#define EP_GOOD_HACC_MM    5000
#define EP_GOOD_SACC_MMPS  1000
bool ep_pvt_good(const uint8_t *pvt);

static inline uint32_t ep_rd_u32(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static inline uint16_t ep_rd_u16(const uint8_t *b) { return (uint16_t)(b[0] | (b[1] << 8)); }
