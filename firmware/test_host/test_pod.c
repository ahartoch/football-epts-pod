/* Runs the real calibration, GPS parser and recording code against a simulated pod.
 * The simulated chips are built from datasheet facts here, separately from the firmware's own axis mapping. */
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ep_bmi_sc.h"
#include "ep_cal.h"
#include "ep_charger.h"
#include "ep_logfmt.h"
#include "ep_ubx.h"
#include "nvs_flash.h"

int g_verbose; char g_log[400];   /* the last log line: says why something was refused */
#define WHY(t) (strstr(g_log, t) != NULL)
static uint8_t nvs[512]; static size_t nvs_len;
int nvs_flash_init(void) { return 0; } int nvs_flash_erase(void) { return 0; }
int nvs_open(const char *n, int m, nvs_handle_t *h) { *h = 1; return m == NVS_READONLY && !nvs_len ? ESP_FAIL : 0; }
int nvs_get_blob(nvs_handle_t h, const char *k, void *p, size_t *n) { if (*n < nvs_len) return -1; memcpy(p, nvs, nvs_len); *n = nvs_len; return 0; }
int nvs_set_blob(nvs_handle_t h, const char *k, const void *p, size_t n) { memcpy(nvs, p, n); nvs_len = n; return 0; }
int nvs_commit(nvs_handle_t h) { return 0; } void nvs_close(nvs_handle_t h) {}
static int paused; esp_err_t ep_charger_set_paused(bool p) { paused = p; return 0; }

/* --- simulated pod: R's rows are the pod axes in world coordinates (world Z up) --- */
static double R[3][3] = {{1,0,0},{0,1,0},{0,0,1}}, w_pod[3], now_s;
static double noise = 1, shake; static int fail_read, swap_mag, glitch;
static const double A_BIAS[3] = {.031,-.022,.045}, A_GAIN[3] = {1.012,.991,1.006}, G_BIAS[3] = {.8,-1.1,.45},
    M_HARD[3] = {310,-190,420}, M_GAIN[3] = {1.06,.97,.99}, H_BIAS[3] = {1.9,-2.4,.8}, FIELD[3] = {0,200,-440};
/* Gyro gain error of the simulated chip, and the correction loaded in it (1 step = 12.5/64 %) */
static const double G_ERR[3] = {.024,-.017,.0295}; static uint8_t chip_gain[3]; static int sc_fail;
static double g_scale(int i) { return (1 + G_ERR[i]) * (1 + ep_bmi_gain_percent(chip_gain[i]) / 100); }
esp_err_t ep_gyro_use_gain(const uint8_t g[3]) { memcpy(chip_gain, g, 3); return ESP_OK; }
esp_err_t ep_gyro_self_cal(uint8_t g[3]) {
    if (sc_fail) return ESP_ERR_INVALID_RESPONSE;
    for (int i = 0; i < 3; i++) g[i] = (uint8_t)(lround((1 / (1 + G_ERR[i]) - 1) * 100 / (12.5 / 64)) & 0x7F);
    return ep_gyro_use_gain(g);
}
/* Simulated BMI323 registers, following the datasheet's start sequence and refusing anything out of order */
static uint16_t rg[128], ext_sel; static int engine, t_ms, sc_t, moved, late, no_ready, order_bad; static uint16_t sc_gain[3];
static void chip_reset(void) { memset(rg, 0, sizeof(rg)); rg[0x20] = 0x28; ext_sel = 7; engine = t_ms = sc_t = order_bad = 0; }
static esp_err_t rd(uint8_t r, uint16_t *v) {
    if (r == 0x11) {
        rg[r] = engine && !no_ready && t_ms >= 40 ? 0x0001 : 0;
        if (sc_t) {
            const int el = t_ms - sc_t;
            if (moved && el > 100) rg[r] = 0x0019; else if (late || el < 350) rg[r] = 0x0805;
            else { rg[r] = 0x0035; if (ext_sel & 4) for (int i = 0; i < 3; i++) rg[0x67 + 2 * i] = sc_gain[i]; }
        }
    }
    if (r == 0x43) rg[r] = engine ? 2 : 0;
    *v = rg[r]; return ESP_OK;
}
static esp_err_t wr(uint8_t r, uint16_t v) {
    if (sc_t) order_bad = 1;                                                    /* no changes while it runs */
    if (r == 0x40) { engine = v == 1 && rg[0x12] == 0x012C && rg[0x14] == 1 && (rg[0x20] >> 12) == 0; if (!engine) order_bad = 1; }
    if (r == 0x42 && rg[0x41] == 0x26) ext_sel = v;
    if (r == 0x7E && v == 0x0101) { const int odr = rg[0x20] & 15; if ((rg[0x20] >> 12) != 7 || odr < 6 || odr > 9 || !engine) order_bad = 1; sc_t = t_ms; }
    rg[r] = v; return ESP_OK;
}
static void dl(uint32_t ms) { t_ms += (int)ms; }
static double g01(void) { double s = 0; for (int i = 0; i < 12; i++) s += rand() / (double)RAND_MAX; return s - 6; }
static int16_t q(double v) { return (int16_t)lround(fmax(-32768, fmin(32767, v))); }
static void step(double dt) {
    now_s += dt; double r[3], n = 0;
    for (int i = 0; i < 3; i++) { r[i] = w_pod[i] * dt * M_PI / 180; n += r[i] * r[i]; }
    n = sqrt(n); if (n < 1e-12) return;
    double k[3] = {r[0]/n,r[1]/n,r[2]/n}, N[3][3], c = cos(n), s = sin(n);
    for (int col = 0; col < 3; col++) {   /* world vectors seen from the pod turn by -w */
        double v[3] = {R[0][col],R[1][col],R[2][col]}, d = k[0]*v[0]+k[1]*v[1]+k[2]*v[2];
        double x[3] = {k[1]*v[2]-k[2]*v[1],k[2]*v[0]-k[0]*v[2],k[0]*v[1]-k[1]*v[0]};
        for (int i = 0; i < 3; i++) N[i][col] = v[i]*c - x[i]*s + k[i]*d*(1-c);
    }
    memcpy(R, N, sizeof(R));
}
void vTaskDelay(int ms) { step(ms / 1000.0); }
esp_err_t ep_sensors_read_12axis(epts_imu12_sample_t *o) {
    if (fail_read) return ESP_FAIL;
    double a[3], g[3], m[3], h[3];
    for (int i = 0; i < 3; i++) {
        double up = R[i][2], f = R[i][0]*FIELD[0]+R[i][1]*FIELD[1]+R[i][2]*FIELD[2];
        a[i] = up * A_GAIN[i] + A_BIAS[i] + noise * .0025 * g01() + shake * g01();
        g[i] = (w_pod[i] + G_BIAS[i]) * g_scale(i) + noise * .1 * g01();
        m[i] = f * M_GAIN[i] + M_HARD[i] + noise * 3 * g01();
        h[i] = up + H_BIAS[i] + noise * .33 * g01();
    }
    o->timestamp_us = (int64_t)llround(now_s * 1e6);
    /* BMI323 on the front, turned 90 degrees: its x arrow points to pod -X, y arrow to pod -Y, z arrow to pod +Z */
    o->bmi_ax = q(-a[0]*2048); o->bmi_ay = q(-a[1]*2048); o->bmi_az = q(a[2]*2048);
    o->bmi_gx = q(-g[0]*16.384); o->bmi_gy = q(-g[1]*16.384); o->bmi_gz = q(g[2]*16.384);
    o->bmi_temp = q((31.5 - 23) * 512);
    /* LIS2MDL: x arrow to pod +X, y arrow to pod -Y, z to +Z. H3LIS331DL: x to -X, y to -Y, z to +Z */
    o->mag_x = q((swap_mag ? -1 : 1) * m[0]/1.5); o->mag_y = q(-m[1]/1.5); o->mag_z = q(m[2]/1.5);
    if (glitch && rand() % 2000 == 0) o->mag_x = 3000;
    o->highg_x = (int16_t)(q(-h[0]/.098) * 16); o->highg_y = (int16_t)(q(-h[1]/.098) * 16); o->highg_z = (int16_t)(q(h[2]/.098) * 16);
    return ESP_OK;
}
static char last[400];
static void reply(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(last, sizeof(last), f, a); va_end(a); }
static int cmd(const char *c) { epts_imu12_sample_t s; bool k = !fail_read && ep_sensors_read_12axis(&s) == 0; assert(ep_cal_handle_line(c, k ? &s : NULL, reply)); if (g_verbose) printf("  %s", last); return strstr(last, "-> OK") != NULL; }
static void face_up(int f) { double s = f & 1 ? -1 : 1; int a = f / 2; memset(R, 0, sizeof(R)); R[a][2] = s; R[(a+1)%3][0] = 1; R[(a+2)%3][1] = s; }
static int sweep(double secs, int flat) {
    assert(cmd("CAL MAG_START") && paused);
    for (int i = 0; i < secs * 100; i++) {
        double t = i * .01; w_pod[0] = flat ? 0 : 90*sin(.31*t); w_pod[1] = flat ? 0 : 80*cos(.23*t+1); w_pod[2] = 60;
        for (int k = 0; k < 10; k++) step(.001);
        epts_imu12_sample_t s; ep_sensors_read_12axis(&s); ep_cal_mag_sweep_feed(&s);
    }
    memset(w_pod, 0, sizeof(w_pod)); int ok = cmd("CAL MAG_STOP"); assert(!paused); return ok;
}
#define T(name, x) do { int ok_ = (x); printf("%-66s %s\n", name, ok_ ? "pass" : "FAIL"); bad += !ok_; } while (0)
#define FLAGS ep_cal_get()->flags

int main(int argc, char **argv) {
    int bad = 0; g_verbose = argc > 2; srand(7); assert(ep_cal_init() == 0);
    fail_read = 1; T("dead sensor: gyro calibration refused, not marked valid", !cmd("CAL GYRO") && FLAGS == 0 && WHY("Sensor read failed")); fail_read = 0;
    shake = .1; T("moving pod: refused", !cmd("CAL GYRO") && FLAGS == 0 && WHY("moved")); shake = 0;
    w_pod[2] = 30; T("slowly turning pod: refused", !cmd("CAL GYRO") && FLAGS == 0 && WHY("turning")); w_pod[2] = 0;
    T("  refused steps leave the old gyro gain in the chip", !chip_gain[0] && !chip_gain[1] && !chip_gain[2]);
    sc_fail = 1; T("gyro self-calibration fails: refused", !cmd("CAL GYRO") && FLAGS == 0); sc_fail = 0;
    T("gyro", cmd("CAL GYRO") && FLAGS == EP_CAL_VALID_GYRO);
    T("  temperature comes from the sensor (31.5 C)", fabsf(ep_cal_get()->gyro_cal_temp_c - 31.5f) < .1f);
    T("  gain correction kept with the calibration", !memcmp(ep_cal_get()->gyro_dgain, chip_gain, 3) && chip_gain[0] == 128 - 12);
    T("solve before all faces: refused", !cmd("CAL ACCEL_SOLVE") && WHY("all 6 faces"));
    face_up(1); T("wrong side up: refused", !cmd("CAL ACCEL_FACE 0") && WHY("Wrong side"));
    T("bad face numbers: refused", !cmd("CAL ACCEL_FACE 6") && !cmd("CAL ACCEL_FACE x") && !cmd("CAL ACCEL_FACE"));
    int ok = 1; for (int f = 0; f < 6; f++) { char c[32]; face_up(f); snprintf(c, 32, "CAL ACCEL_FACE %d", f); ok &= cmd(c); }
    T("six faces and solve", ok && cmd("CAL ACCEL_SOLVE") && (FLAGS & 9) == 9);
    face_up(4); T("flat turn only: magnetometer refused", !sweep(30, 1) && !(FLAGS & 4) && (printf("  reason: %s\n", g_log), 1));
    swap_mag = 1; T("mirrored magnetometer axis: refused by the gyro check", !sweep(40, 0) && !(FLAGS & 4) && WHY("disagree")); swap_mag = 0;
    T("short sweep: refused", !sweep(5, 0) && WHY("samples"));
    glitch = 1; T("full sweep, with glitches in the data", sweep(40, 0)); glitch = 0; printf("  %s\n", g_log);
    T("everything valid, then save", FLAGS == EP_CAL_VALID_ALL && cmd("CAL SAVE"));
    const epts_cal_t saved = *ep_cal_get();

    double ea = 0, eg = 0, em = 0, eh = 0;
    for (int i = 0; i < 300; i++) {
        w_pod[0] = 40; w_pod[1] = -70; w_pod[2] = 25; step(.05);
        noise = 0; epts_imu12_sample_t s; epts_imu12_cal_t c; ep_sensors_read_12axis(&s); ep_cal_apply(&s, &c); noise = 1;
        double av = (M_GAIN[0]+M_GAIN[1]+M_GAIN[2])/3;
        const float A[3]={c.ax,c.ay,c.az},G[3]={c.gx,c.gy,c.gz},M[3]={c.mx,c.my,c.mz},H[3]={c.hgx,c.hgy,c.hgz};
        for (int k = 0; k < 3; k++) {
            double f = (R[k][0]*FIELD[0]+R[k][1]*FIELD[1]+R[k][2]*FIELD[2])*av;
            ea = fmax(ea, fabs(A[k]-R[k][2])); eg = fmax(eg, fabs(G[k]-w_pod[k])); em = fmax(em, fabs(M[k]-f)); eh = fmax(eh, fabs(H[k]-R[k][2]));
        }
    }
    memset(w_pod, 0, sizeof(w_pod));
    printf("  worst error after calibration: accel %.4f g, gyro %.3f dps, mag %.1f mG, high-g %.3f g\n", ea, eg, em, eh);
    T("calibrated values match the truth", ea < .003 && eg < .1 && em < 12 && eh < .15);
    ep_cal_reset_defaults(); assert(ep_cal_init() == 0); T("calibration survives a restart", !memcmp(&saved, ep_cal_get(), sizeof(saved)));
    nvs[40] ^= 1; assert(ep_cal_init() == 0); T("damaged saved calibration is rejected", FLAGS == 0); nvs[40] ^= 1; ep_cal_init();

    memset(chip_gain, 0, 3); T("reset command clears the gain in the chip too", (chip_gain[0] = 9) && cmd("CAL RESET") && !chip_gain[0]);
    ep_cal_init(); ep_gyro_use_gain(ep_cal_get()->gyro_dgain);   /* as main.c does at start-up */
    T("  and the saved one comes back at the next start", chip_gain[0] && !memcmp(chip_gain, saved.gyro_dgain, 3));

    const ep_bmi_io_t io = { rd, wr, dl }; uint8_t gg[3] = {1, 2, 3}; const uint8_t was[3] = {1, 2, 3};
    #define SC(a, b, c) (chip_reset(), sc_gain[0] = a, sc_gain[1] = b, sc_gain[2] = c, ep_bmi_gyro_self_cal(&io, gg))
    T("gyro self-calibration: datasheet sequence, sensitivity only", SC(124, 2, 7) == ESP_OK && !order_bad && ext_sel == 5 && gg[0] == 124 && gg[1] == 2 && gg[2] == 7);
    T("  124 is read as -0.78 %", fabsf(ep_bmi_gain_percent(124) + .78125f) < 1e-6f && ep_bmi_gain_percent(7) > 1.36f);
    memcpy(gg, was, 3); int r1 = 1;
    moved = 1; r1 &= SC(1, 1, 1) != ESP_OK && WHY("moved"); moved = 0;
    late = 1; r1 &= SC(1, 1, 1) != ESP_OK && WHY("did not finish"); late = 0;
    no_ready = 1; r1 &= SC(1, 1, 1) != ESP_OK && WHY("not ready"); no_ready = 0;
    r1 &= SC(1, 40, 1) != ESP_OK && WHY("not believable");
    T("  moved, stuck, dead or absurd results: refused, old gain kept", r1 && !memcmp(gg, was, 3));

    ep_ubx_parser_t p = {0}; uint8_t f[160]; int got = 0;
    ep_ubx_cfg_t it[] = {{0x40520001,115200},{0x30210001,100},{0x20910007,1},{0x10740002,0}};
    size_t n = ep_ubx_valset(f, sizeof(f), it, 4);
    const uint8_t want[] = {0xB5,0x62,6,0x8A,4+16+4+2+1+1,0,0,1,0,0,1,0,0x52,0x40,0,0xC2,1,0,1,0,0x21,0x30,100,0,7,0,0x91,0x20,1,2,0,0x74,0x10,0};
    T("GPS settings message is byte-exact", n == sizeof(want) + 2 && !memcmp(f, want, sizeof(want)));
    ep_ubx_cfg_t pulse[] = {{0x20050023,1},{0x20050030,1},{0x40050024,1},{0x40050025,1},{0x40050004,0},{0x40050005,100000},
                            {0x10050009,1},{0x10050008,1},{0x1005000a,1},{0x1005000b,1},{0x2005000c,1},{0x10050007,1}};
    n = ep_ubx_valset(f, sizeof(f), pulse, 12);
    const uint8_t want_pulse[] = {0xB5,0x62,0x06,0x8A,0x4C,0x00,0x00,0x01,0x00,0x00,0x23,0x00,0x05,0x20,0x01,0x30,0x00,0x05,0x20,0x01,0x24,0x00,0x05,0x40,0x01,0x00,0x00,0x00,0x25,0x00,0x05,0x40,0x01,0x00,0x00,0x00,0x04,0x00,0x05,0x40,0x00,0x00,0x00,0x00,0x05,0x00,0x05,0x40,0xA0,0x86,0x01,0x00,0x09,0x00,0x05,0x10,0x01,0x08,0x00,0x05,0x10,0x01,0x0A,0x00,0x05,0x10,0x01,0x0B,0x00,0x05,0x10,0x01,0x0C,0x00,0x05,0x20,0x01,0x07,0x00,0x05,0x10,0x01,0xD8,0xC5};
    T("GPS time-pulse settings message is byte-exact", n == sizeof(want_pulse) && !memcmp(f, want_pulse, sizeof(want_pulse)));
    uint8_t poll[8]; const uint8_t want_poll[] = {0xB5,0x62,0x0A,0x04,0,0,0x0E,0x34};
    ep_ubx_poll(poll, UBX_CLASS_MON, UBX_MON_VER); T("receiver version request is byte-exact", !memcmp(poll, want_poll, 8));
    uint8_t gp[92] = {0}; gp[20] = 3; gp[21] = 1; gp[23] = 6; gp[40] = 0x88; gp[41] = 0x13; gp[68] = 0xE8; gp[69] = 3;   /* exactly on every limit */
    int gate = ep_pvt_good(gp);
    #define BAD(at, v) do { uint8_t c_[92]; memcpy(c_, gp, 92); c_[at] = v; gate &= !ep_pvt_good(c_); } while (0)
    BAD(20, 2); BAD(21, 0); BAD(23, 5); BAD(40, 0x89); BAD(42, 1); BAD(68, 0xE9); BAD(78, 1);
    T("GPS-ready light: good fix accepted, each kind of poor fix refused", gate);
    const char *junk = "$GNGGA,\xB5\xB5"; for (size_t i = 0; i < strlen(junk); i++) got += ep_ubx_feed(&p, (uint8_t)junk[i]);
    for (size_t i = 0; i < n; i++) got += ep_ubx_feed(&p, f[i]);
    T("GPS parser finds a message after junk", got == 1 && p.id == 0x8A);
    f[12] ^= 4; for (int r = 0; r < 2; r++) { for (size_t i = 0; i < n; i++) got += ep_ubx_feed(&p, f[i]); f[12] ^= 4; if (r == 0) assert(got == 1); }
    T("corrupted message dropped, next one received", got == 2 && p.bad_checksums == 1);

    /* A 60 s session with a turning pod, a 30 ppm fast clock and jittery reads */
    FILE *o = fopen(argv[1], "wb"); static ept_file_header_t h; static uint8_t b[EPT_BLOCK_SIZE]; uint32_t seq = 0;
    ept_header_init(&h, 7, "test", ep_cal_get()); fwrite(&h, sizeof(h), 1, o); ept_block_begin(b);
    #define ADD(ty, t, x, xl, y, yl) do { if (!ept_block_add(b, ty, t, x, xl, y, yl)) { ept_block_finish(b, seq++); fwrite(b, sizeof(b), 1, o); ept_block_begin(b); assert(ept_block_add(b, ty, t, x, xl, y, yl)); } } while (0)
    face_up(4); noise = 0; now_s = 0; w_pod[2] = 45; epts_imu12_sample_t s; int16_t im[8][6], hg[20][3]; int ni = 0, nh = 0; int64_t first = 0;
    for (int ms2 = 0; ms2 < 120000; ms2++) {   /* half-millisecond steps */
        if (ms2 % 1000 == 0) step(.5);
        double us = ms2 * 500.0 * 1.00003; int64_t t = 5000000 + (int64_t)us; ep_sensors_read_12axis(&s);
        if (ms2 % 5 == 0) { memcpy(im[ni++], &s.bmi_ax, 12); if (ni == 8) { ADD(EPT_REC_IMU, t + rand() % 2500, &s.bmi_temp, 2, im, sizeof(im)); ni = 0; } }
        if (ms2 % 2 == 0) { if (!nh) first = t; memcpy(hg[nh++], &s.highg_x, 6); if (nh == 20) { uint32_t sp = (uint32_t)(t - first); ADD(EPT_REC_HIGHG, t, &sp, 4, hg, sizeof(hg)); nh = 0; } }
        if (ms2 % 20 == 0) ADD(EPT_REC_MAG, t, &s.mag_x, 6, NULL, 0);
        if (ms2 % 2000 == 0) { uint32_t c = ms2 / 2000; ADD(EPT_REC_PPS, t, &c, 4, NULL, 0); }
        if (ms2 % 200 == 0) {
            uint8_t v[92] = {0}, d[18] = {0}; uint32_t itow = ms2 / 2; memcpy(v, &itow, 4); memcpy(d, &itow, 4);
            v[4] = 2026 & 255; v[5] = 2026 >> 8; v[6] = 12; v[7] = 30; v[8] = 18; v[9] = 5; v[10] = (uint8_t)(ms2 / 2000); v[11] = 7;
            int32_t nano = (ms2 % 2000) * 500000, lon = 21234567, lat = 414321234, gs = 7250; memcpy(v + 16, &nano, 4); v[20] = 3; v[21] = 1; v[23] = 17;
            memcpy(v + 24, &lon, 4); memcpy(v + 28, &lat, 4); memcpy(v + 60, &gs, 4); d[6] = 140; d[10] = 111; d[12] = 85;
            if (ms2 % 2000 == 0) {   /* 3 satellites used at 40 dBHz, one weak and unused; no interference */
                uint8_t sat[8 + 48] = {0}, rf[28] = {0}, ver[70] = "ROM SPG 5.10"; sat[4] = 1; sat[5] = 4; rf[1] = 1; rf[5] = 1;
                for (int k = 0; k < 4; k++) { sat[10 + 12 * k] = k < 3 ? 40 : 12; sat[16 + 12 * k] = k < 3 ? 0x0F : 0x04; }
                memcpy(ver + 40, "MOD=MAX-M10S", 12);
                ADD(EPT_REC_SAT, t, sat, sizeof(sat), NULL, 0); ADD(EPT_REC_RF, t, rf, sizeof(rf), NULL, 0);
                if (ms2 == 0) ADD(EPT_REC_GNSSVER, t, ver, sizeof(ver), NULL, 0);
            }
            ADD(EPT_REC_PVT, t + 60000, v, 92, NULL, 0); ADD(EPT_REC_DOP, t + 61000, d, 18, NULL, 0);
        }
        if (ms2 % 2000 == 700) { const uint8_t hr[] = {0x16, 150, 0x9A, 1, 0x90, 1}; ADD(EPT_REC_HR, t, hr, sizeof(hr), NULL, 0); }
        if (ms2 % 2000 == 1999) { ept_status_t st = {.vsys_mv = 3900}; ADD(EPT_REC_STATUS, t, &st, sizeof(st), NULL, 0); }
    }
    ept_block_finish(b, seq++); fwrite(b, sizeof(b), 1, o); fclose(o);
    printf("%s\n", bad ? "FAILED" : "all firmware logic checks passed"); return bad != 0;
}
