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
import datetime
t0 = datetime.datetime(2026, 12, 30, 18, 5, tzinfo=datetime.timezone.utc).timestamp()
worst = max(abs(float(r['utc_unix_s']) - t0 - i * .0025) for i, r in enumerate(imu) if i > 2000)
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
