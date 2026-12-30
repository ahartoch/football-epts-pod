#pragma once
/* u-blox M10 binary protocol: message parser and configuration builder (UBX-21035062). No ESP-IDF dependency. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UBX_CLASS_NAV    0x01
#define UBX_CLASS_ACK    0x05
#define UBX_CLASS_CFG    0x06
#define UBX_NAV_PVT      0x07
#define UBX_NAV_DOP      0x04
#define UBX_ACK_ACK      0x01
#define UBX_CFG_VALSET   0x8A
#define UBX_NAV_PVT_LEN  92
#define UBX_NAV_DOP_LEN  18
#define UBX_MAX_PAYLOAD  128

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

static inline uint16_t ep_rd_u16(const uint8_t *b) { return (uint16_t)(b[0] | (b[1] << 8)); }
