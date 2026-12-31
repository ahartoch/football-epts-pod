import csv, os, random, sys, tempfile
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import ept_convert as E
src = sys.argv[1]; d = tempfile.mkdtemp()
info, n = E.convert(src, d)
load = lambda f, p=d: list(csv.DictReader(open(os.path.join(p, f))))
imu, hg, mag, g = load('imu.csv'), load('highg.csv'), load('mag.csv'), load('gnss.csv')
assert (n['imu'], n['highg'], n['mag'], n['gnss']) == (24000, 60000, 6000, 600), n
mean = lambda R, k: sum(float(r[k]) for r in R) / len(R)
assert abs(mean(imu, 'az_g') - 1) < .003 and abs(mean(imu, 'ax_g')) < .003 and abs(mean(imu, 'gz_dps') - 45) < .1
assert abs(mean(hg, 'az_g') - 1) < .15 and abs(mean(mag, 'mz_mG') + 443) < 12
assert g[5]['hdop'] == '0.85' and g[5]['vdop'] == '1.11' and g[5]['pdop'] == '1.40' and g[5]['lat'] == '41.4321234' and g[5]['speed_mps'] == '7.250'
assert g[13]['utc'] == '2026-12-30T18:05:01.300Z'
h = load('heart.csv')
assert n['heart'] == 60 and h[3]['heart_rate_bpm'] == '150' and h[3]['skin_contact'] == '1' and h[3]['beat_intervals_ms'] == '400 391', h[3]
assert E.heart(bytes([0x00, 72])) == (72, '', []) and E.heart(bytes([0x04, 0])) == (0, 0, [])
assert E.heart(bytes([0x19, 44, 1, 9, 9, 0, 4])) == (300, '', [1000.0])      # 16-bit rate, energy field, one interval
assert E.heart(b'') is None and E.heart(bytes([1, 5])) is None
print('heart-rate checks passed')
import datetime, json, math, random
t0 = datetime.datetime(2026, 12, 30, 18, 5, tzinfo=datetime.timezone.utc).timestamp()
worst = max(abs(float(r['utc_unix_s']) - t0 - i * .0025) for i, r in enumerate(imu) if i > 2000)
late = max(abs(float(r['utc_unix_s']) - t0 - i * .1) for i, r in enumerate(g))
pod = max(abs(float(r['pod_time_s']) - 5 - i * .1 * 1.00003) for i, r in enumerate(g))
print(f'converter: worst GPS time error {late * 1000:.2f} ms, {pod * 1000:.2f} ms against the motion clock'); assert late < .002 and pod < .002
print(f'converter: worst motion-sample time error {worst * 1000:.2f} ms'); assert worst < .0025
b = bytearray(open(src, 'rb').read()); b[512 + 4096 * 10 + 99] ^= 1; bad = src + '.bad'; open(bad, 'wb').write(b[:-1000])
i2, n2 = E.convert(bad, tempfile.mkdtemp())
assert i2['bad_blocks'] == 1 and i2['missing_blocks'] == 1 and i2['tail_bytes'] == 3096 and n2['imu'] > 23500
print('converter checks passed, including a damaged and cut-off file')
name, gaps = E.fifa(src, d, 'epts', 'black19')
F = list(csv.DictReader(open(name)))
assert os.path.basename(name) == 'epts_black19_30122026_180500.csv' and gaps == 0 and len(F) == 600
assert F[13] == {'Frame': '13', 'Time': '2026-12-30T18:05:01.300Z', 'Latitude': '41.4321234', 'Longitude': '2.1234567', 'Speed': '7.250'}, F[13]
assert E.fifa(bad, tempfile.mkdtemp(), 'epts', 'black19')[1] > 0
print('FIFA export checks passed')

q = json.load(open(os.path.join(d, 'quality.json')))
assert q['gps'] == 'good' and q['motion'] == 'good' and q['reasons'] == [] and q['median_signal_dbhz'] == 40, q
assert q['gyro_gain_percent'] == [-2.34, 1.76, -2.93], q['gyro_gain_percent']
assert q['receiver'] == ['ROM SPG 5.10', 'MOD=MAX-M10S'] and abs(q['checked']['distance_m'] - 435) < 1 and all(r['reject'] == '' for r in g)

# --- false data: each fault below must not reach the numbers ---
random.seed(5)
def ep(speeds, sd=0.1, **kw):
    return [dict(dict(i=i, second=i // 10, fix_ok=True, sats=15, h_acc=1.0, speed_acc=.2, hdop=.8, speed=abs(v + random.gauss(0, sd))), **kw) for i, v in enumerate(speeds)]
moving, resting = lambda s: False, lambda s: True
dist = lambda c: sum(c.values()) / 10
def numbers(e, still=moving):
    r, c, a = E.check_gnss(e, still)
    return r, c, a, E.efforts(c, **E.SPRINT), E.efforts(a, **E.EFFORT), E.efforts({i: -x for i, x in a.items()}, **E.EFFORT)

r, c, a, *n = numbers(ep([3.0] * 36000, .2)); assert n == [0, 0, 0] and abs(dist(c) - 10800) < 20, (n, dist(c))
r, c, a, *n = numbers(ep([0.0] * 36000), resting); raw = dist({e['i']: e['speed'] for e in ep([0.0] * 36000)})
print(f'standing for an hour: raw {raw:.0f} m, checked {dist(c):.0f} m'); assert dist(c) < 1 and raw > 200

run = [1.0] * 50 + [1 + 8 * (1 - math.exp(-i / 11)) for i in range(45)]; run += [run[-1] - .5 * k for k in range(1, 16)] + [1.0] * 50
r, c, a, *n = numbers(ep(run)); print(f'one sprint: true top {max(run):.2f}, checked {max(c.values()):.2f} m/s, counts {n}')
assert n == [1, 1, 1] and abs(max(c.values()) - max(run)) < .25 and not r

e = ep([3.0] * 600); e[200]['speed'] = 9.5; e[300]['speed'] = e[301]['speed'] = 8.5; e[400]['speed'] = 25
r, c, a, *n = numbers(e); assert r == {200: 'spike', 300: 'spike', 301: 'spike', 400: 'impossible speed'} and n == [0, 0, 0] and max(c.values()) < 3.5
e = ep([0.0] * 300);
for x in e[100:200]: x['speed'] = 7.6
r, c, a, *n = numbers(e, resting); assert n == [0, 0, 0] and r[150] == 'body at rest' and max(c.values()) < .5
for key, val, why in (('fix_ok', False, 'no fix'), ('sats', 5, 'few satellites'), ('h_acc', 5.1, 'position error'), ('speed_acc', 1.1, 'speed error'), ('hdop', 2.1, 'hdop')):
    e = ep([8.0] * 300)
    for x in e[100:200]: x[key] = val
    r, c, a, *n = numbers(e); assert set(r.values()) == {why} and len(r) == 100 and not any(100 <= i < 200 for i in c), why
e = [x for x in ep([3.0] * 300) if not 100 <= x['i'] < 104]; assert len(numbers(e)[1]) == 300          # 0.4 s lost: bridged
e = [x for x in ep([3.0] * 300) if not 100 <= x['i'] < 110]; assert len(numbers(e)[1]) == 290          # 1 s lost: left empty
assert E.efforts({**{i: 8 for i in range(6)}, **{i: 8 for i in range(20, 26)}}, **E.SPRINT) == 0        # two halves are not one sprint
assert E.efforts({i: v for i, v in enumerate([4] * 6 + [2] + [4] * 6 + [-1] + [4] * 6)}, **E.EFFORT) == 2   # a dip is not a new effort
assert numbers([])[1] == {}
print('false-data checks passed')
