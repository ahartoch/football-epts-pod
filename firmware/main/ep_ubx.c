#include "ep_ubx.h"

bool ep_ubx_feed(ep_ubx_parser_t *p, uint8_t c) {
    if (p->state >= 2 && p->state <= 6) {   /* class, id, length and payload are checksummed */
        p->ck_a = (uint8_t)(p->ck_a + c);
        p->ck_b = (uint8_t)(p->ck_b + p->ck_a);
    }
    switch (p->state) {
    case 0: if (c == 0xB5) p->state = 1; break;
    case 1:
        p->state = c == 0x62 ? 2 : (c == 0xB5 ? 1 : 0);
        p->ck_a = p->ck_b = 0;
        break;
    case 2: p->cls = c; p->state = 3; break;
    case 3: p->id = c; p->state = 4; break;
    case 4: p->len = c; p->state = 5; break;
    case 5:
        p->len |= (uint16_t)(c << 8);
        p->pos = 0;
        p->state = p->len > UBX_MAX_PAYLOAD ? 0 : (p->len ? 6 : 7);
        break;
    case 6:
        p->payload[p->pos++] = c;
        if (p->pos == p->len) p->state = 7;
        break;
    case 7:
        if (c == p->ck_a) { p->state = 8; break; }
        p->bad_checksums++;
        p->state = 0;
        break;
    default:
        p->state = 0;
        if (c == p->ck_b) return true;
        p->bad_checksums++;
    }
    return false;
}

size_t ep_ubx_valset(uint8_t *out, size_t cap, const ep_ubx_cfg_t *items, size_t count) {
    size_t n = 10;
    if (cap < n) return 0;
    for (size_t i = 0; i < count; i++) {
        /* bits 30:28 of the key give the value size: 1 = bit, 2 = 1 byte, 3 = 2 bytes, 4 = 4 bytes */
        const unsigned code = (items[i].key >> 28) & 7;
        const unsigned size = code <= 2 ? 1 : (code == 3 ? 2 : 4);
        if (n + 4 + size + 2 > cap) return 0;
        for (unsigned k = 0; k < 4; k++) out[n++] = (uint8_t)(items[i].key >> (8 * k));
        for (unsigned k = 0; k < size; k++) out[n++] = (uint8_t)(items[i].value >> (8 * k));
    }
    const size_t len = n - 6;
    out[0] = 0xB5; out[1] = 0x62; out[2] = UBX_CLASS_CFG; out[3] = UBX_CFG_VALSET;
    out[4] = (uint8_t)len; out[5] = (uint8_t)(len >> 8);
    out[6] = 0;      /* version */
    out[7] = 0x01;   /* RAM layer: re-sent at every power-up */
    out[8] = out[9] = 0;
    uint8_t a = 0, b = 0;
    for (size_t i = 2; i < n; i++) { a = (uint8_t)(a + out[i]); b = (uint8_t)(b + a); }
    out[n++] = a; out[n++] = b;
    return n;
}

void ep_ubx_poll(uint8_t out[8], uint8_t cls, uint8_t id) {
    uint8_t a = 0, b = 0;
    out[0] = 0xB5; out[1] = 0x62; out[2] = cls; out[3] = id; out[4] = out[5] = 0;
    for (size_t i = 2; i < 6; i++) { a = (uint8_t)(a + out[i]); b = (uint8_t)(b + a); }
    out[6] = a; out[7] = b;
}

bool ep_pvt_good(const uint8_t *p) {
    return p[20] == 3 && (p[21] & 1) && !(p[78] & 1)       /* 3D, gnssFixOK, not invalidLlh */
        && p[23] >= EP_GOOD_MIN_SATS && ep_rd_u32(p + 40) <= EP_GOOD_HACC_MM && ep_rd_u32(p + 68) <= EP_GOOD_SACC_MMPS;
}
