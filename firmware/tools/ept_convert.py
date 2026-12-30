#!/usr/bin/env python3
"""Turns a pod recording (.EPT) into CSV files. Python 3 only, no packages needed.

    python3 ept_convert.py S00001.EPT [output_folder]
    python3 ept_convert.py --fifa SYSTEMNAME PLAYERID S00001.EPT [output_folder]

The second form also writes the position and speed file asked for in the FIFA EPTS Test Manual (May 2025, 3.1).

Writes imu.csv, highg.csv, mag.csv, gnss.csv, heart.csv (with a paired strap) and status.csv with the unit's calibration applied, in pod
axes: +X right, +Y towards the LED end, +Z out of the LED face. Damaged blocks are skipped and reported.
"""
import csv, datetime, math, os, statistics, struct, sys, zlib

HEADER, BLOCK = 512, 4096
IMU, HIGHG, MAG, PVT, DOP, PPS, STATUS, HR = range(1, 9)


def read(path):
    data = open(path, 'rb').read()
    h = data[:HEADER]
    if h[:4] != b'EPT1':
        raise SystemExit('Not an EPT1 recording')
    if zlib.crc32(h[:HEADER - 4]) != struct.unpack_from('<I', h, HEADER - 4)[0]:
        raise SystemExit('File header is damaged')
    version, _, block, session, *rates = struct.unpack_from('<HHIIHHHH', h, 4)
    if version != 1 or block != BLOCK:
        raise SystemExit(f'Unsupported recording version {version}')
    f = struct.unpack_from('<37f', h, 52 + 12)
    cal = dict(flags=struct.unpack_from('<I', h, 52 + 8)[0], a_bias=f[0:3], a_mat=f[3:12], g_bias=f[12:15],
               g_slope=f[15:18], g_temp=f[18], m_hard=f[19:22], m_soft=f[22:31], h_bias=f[31:34], h_scale=f[34:37])
    info = dict(session=session, rates=rates, firmware=h[24:48].split(b'\0')[0].decode('ascii', 'replace'), cal=cal)
    records, bad, missing, expect = [], 0, 0, 0
    for o in range(HEADER, len(data) - BLOCK + 1, BLOCK):
        b = data[o:o + BLOCK]
        magic, seq, used, _, crc = struct.unpack_from('<IIHHI', b)
        if magic != 0x4B4C4245 or zlib.crc32(b[:12] + b'\0\0\0\0' + b[16:]) != crc:
            bad += 1
            continue
        missing += max(0, seq - expect)
        expect = seq + 1
        p = 16
        while p < 16 + used:
            kind, _, n, t = struct.unpack_from('<BBHq', b, p)
            records.append((kind, t, b[p + 12:p + 12 + n]))
            p += 12 + n
    info.update(bad_blocks=bad, missing_blocks=missing, tail_bytes=(len(data) - HEADER) % BLOCK)
    return info, records


def heart(d):
    """Bluetooth Heart Rate Measurement -> bpm, skin contact (1, 0 or '' if not reported), beat intervals in ms."""
    if len(d) < (3 if d and d[0] & 1 else 2):
        return None
    flags, p = d[0], 1
    bpm = struct.unpack_from('<H', d, 1)[0] if flags & 1 else d[1]
    p += 2 if flags & 1 else 1
    p += 2 if flags & 8 else 0          # energy used: not needed
    rr = [struct.unpack_from('<H', d, i)[0] * 1000 / 1024 for i in range(p, len(d) - 1, 2)] if flags & 16 else []
    return bpm, (flags >> 1 & 1) if flags & 4 else '', rr


def mat(m, v):
    return [sum(m[3 * r + c] * v[c] for c in range(3)) for r in range(3)]


def utc_offset(records):
    """Seconds to add to pod time to get UTC, as a function; None without a GPS time."""
    rough = []
    for k, t, d in records:
        if k == PVT and d[11] & 7 == 7:
            y, mo, dd, hh, mi, ss = struct.unpack_from('<HBBBBB', d, 4)
            u = datetime.datetime(y, mo, dd, hh, mi, min(ss, 59), tzinfo=datetime.timezone.utc).timestamp()
            rough.append(u + max(0, ss - 59) + struct.unpack_from('<i', d, 16)[0] * 1e-9 - t * 1e-6)
    if not rough:
        return None
    r = statistics.median(rough)          # late by the message delay, well under half a second
    pts = [(t * 1e-6, round(t * 1e-6 + r) - t * 1e-6) for k, t, _ in records if k == PPS]
    if len(pts) < 3:
        return lambda t: r
    mt, mo = statistics.fmean(p[0] for p in pts), statistics.median(p[1] for p in pts)
    pts = [p for p in pts if abs(p[1] - mo) < 0.05]
    mt, mo = statistics.fmean(p[0] for p in pts), statistics.fmean(p[1] for p in pts)
    var = sum((p[0] - mt) ** 2 for p in pts)
    slope = sum((p[0] - mt) * (p[1] - mo) for p in pts) / var if var else 0.0
    return lambda t: mo + slope * (t - mt)


def smooth_times(batches, nominal_hz):
    """Sample times from (read time, sample count): the reads jitter, the sensor clock does not."""
    if not batches:
        return []
    T, out, est = 1.0 / nominal_hz, [], None
    n = sum(b[1] for b in batches[1:])
    span = batches[-1][0] - batches[0][0]
    if n > 1000 and abs(span / n / T - 1) < 0.05:
        T = span / n
    for t, c in batches:
        newest = t - T / 2                # on average the newest sample is half a period old
        est = newest if est is None else est + c * T
        if abs(newest - est) > 0.02:      # a gap: samples were lost
            est = newest
        est += 0.05 * (newest - est)
        out.append([est - (c - 1 - i) * T for i in range(c)])
    return out


def convert(path, out):
    info, rec = read(path)
    c = info['cal']
    offset = utc_offset(rec)
    os.makedirs(out, exist_ok=True)

    def stamp(t):
        return [f'{t:.6f}', f'{t + offset(t):.6f}' if offset else '']

    def table(name, header, rows):
        n = 0
        with open(os.path.join(out, name), 'w', newline='') as f:
            w = csv.writer(f)
            w.writerow(['pod_time_s', 'utc_unix_s'] + header)
            for r in rows:
                w.writerow(r)
                n += 1
        return n

    counts = {}
    b = [(t * 1e-6, (len(d) - 2) // 12, d) for k, t, d in rec if k == IMU]

    def imu_rows():
        for times, (_, n, d) in zip(smooth_times([x[:2] for x in b], info['rates'][0]), b):
            raw_t = struct.unpack_from('<h', d)[0]
            temp = None if raw_t == -32768 else raw_t / 512 + 23
            for i, t in enumerate(times):
                ax, ay, az, gx, gy, gz = struct.unpack_from('<6h', d, 2 + 12 * i)
                a = [-ax / 2048, -ay / 2048, az / 2048]     # U8 on the front, turned 90 degrees (same as ep_cal_raw_to_pod)
                g = [-gx / 16.384, -gy / 16.384, gz / 16.384]
                a = mat(c['a_mat'], [a[j] - c['a_bias'][j] for j in range(3)])
                dt = 0 if temp is None else temp - c['g_temp']
                g = [g[j] - c['g_bias'][j] - c['g_slope'][j] * dt for j in range(3)]
                yield stamp(t) + [f'{v:.5f}' for v in a] + [f'{v:.4f}' for v in g] + ['' if temp is None else f'{temp:.1f}']
    counts['imu'] = table('imu.csv', ['ax_g', 'ay_g', 'az_g', 'gx_dps', 'gy_dps', 'gz_dps', 'temp_c'], imu_rows())

    def highg_rows():
        for k, t, d in rec:
            if k != HIGHG:
                continue
            span, n = struct.unpack_from('<I', d)[0] * 1e-6, (len(d) - 4) // 6
            for i in range(n):
                x, y, z = struct.unpack_from('<3h', d, 4 + 6 * i)
                v = [-(x >> 4) * .098, -(y >> 4) * .098, (z >> 4) * .098]
                yield stamp(t * 1e-6 - span * (1 - i / max(1, n - 1))) + [f"{(v[j] - c['h_bias'][j]) * c['h_scale'][j]:.3f}" for j in range(3)]
    counts['highg'] = table('highg.csv', ['ax_g', 'ay_g', 'az_g'], highg_rows())

    def mag_rows():
        for k, t, d in rec:
            if k == MAG:
                x, y, z = struct.unpack('<3h', d)
                v = [1.5 * x, -1.5 * y, 1.5 * z]
                yield stamp(t * 1e-6) + [f'{q:.2f}' for q in mat(c['m_soft'], [v[j] - c['m_hard'][j] for j in range(3)])]
    counts['mag'] = table('mag.csv', ['mx_mG', 'my_mG', 'mz_mG'], mag_rows())

    dops = {struct.unpack_from('<I', d)[0]: struct.unpack_from('<7H', d, 4) for k, _, d in rec if k == DOP}

    def gnss_rows():
        for k, t, d in rec:
            if k != PVT:
                continue
            itow = struct.unpack_from('<I', d)[0]
            y, mo, dd, hh, mi, ss, valid = struct.unpack_from('<HBBBBBB', d, 4)
            nano, fix, flags, _, sv, lon, lat, _, msl, hacc, vacc, vn, ve, vd, gs, head, sacc = \
                struct.unpack_from('<iBBBBiiiiIIiiiiiI', d, 16)
            u = ''
            if valid & 3 == 3:
                u = (datetime.datetime(y, mo, dd, hh, mi, min(ss, 59)) + datetime.timedelta(
                    seconds=max(0, ss - 59), microseconds=nano / 1000)).isoformat(timespec='milliseconds') + 'Z'
            dop = dops.get(itow)
            q = ['', '', ''] if dop is None else [f'{dop[4] / 100:.2f}', f'{dop[3] / 100:.2f}', f'{dop[1] / 100:.2f}']
            yield stamp(t * 1e-6) + [u, fix if flags & 1 else 0, sv, f'{lat * 1e-7:.7f}', f'{lon * 1e-7:.7f}', f'{msl / 1000:.3f}',
                                     f'{gs / 1000:.3f}', f'{head * 1e-5:.2f}', f'{vn / 1000:.3f}', f'{ve / 1000:.3f}', f'{vd / 1000:.3f}',
                                     f'{hacc / 1000:.3f}', f'{vacc / 1000:.3f}', f'{sacc / 1000:.3f}'] + q
    counts['gnss'] = table('gnss.csv', ['utc', 'fix', 'satellites', 'lat', 'lon', 'height_m', 'speed_mps', 'heading_deg', 'vel_n', 'vel_e',
                                        'vel_d', 'h_acc_m', 'v_acc_m', 'speed_acc_mps', 'hdop', 'vdop', 'pdop'], gnss_rows())
    hr = [(t, heart(d)) for k, t, d in rec if k == HR]
    hr = [(t, h) for t, h in hr if h]
    if hr:
        counts['heart'] = table('heart.csv', ['heart_rate_bpm', 'skin_contact', 'beat_intervals_ms'],
                                (stamp(t * 1e-6) + [h[0], h[1], ' '.join(f'{v:.0f}' for v in h[2])] for t, h in hr))
    st = [(t, struct.unpack('<HHIIII', d)) for k, t, d in rec if k == STATUS]
    table('status.csv', ['battery_v', 'imu_overflows', 'highg_overruns', 'dropped_records', 'bus_errors', 'gnss_bad_checksums'],
          (stamp(t * 1e-6) + [s[0] / 1000] + list(s[1:]) for t, s in st))

    length = (rec[-1][1] - rec[0][1]) * 1e-6 if rec else 0
    print(f"Session {info['session']}, firmware {info['firmware']}, {length / 60:.1f} min")
    for name, hz in zip(('imu', 'highg', 'mag', 'gnss'), info['rates']):
        print(f"  {name:6}{counts[name]:>10} samples, {counts[name] / length if length else 0:7.1f} per second (expected {hz})")
    if hr:
        print(f"  heart {counts['heart']:>10} readings, {100 * min(1, counts['heart'] / length if length else 0):.0f}% of the session covered")
    names = [n for i, n in enumerate(('accelerometer', 'gyro', 'magnetometer', 'high-g')) if not c['flags'] >> i & 1]
    if names:
        print('  WARNING: not calibrated:', ', '.join(names))
    if not offset:
        print('  WARNING: no GPS time; utc columns are empty')
    if info['bad_blocks'] or info['missing_blocks'] or info['tail_bytes']:
        print(f"  WARNING: {info['bad_blocks']} damaged and {info['missing_blocks']} missing blocks, {info['tail_bytes']} bytes cut off at the end")
    if st and any(st[-1][1][1:]):
        print('  WARNING: sensor or card problems were counted; see the last line of status.csv')
    return info, counts


def fifa(path, out, system, player):
    """systemname_playerid_DDMMYYYY_time.csv with frame, UTC time, latitude, longitude and speed in m/s."""
    rows, start, lost = [], None, 0
    for k, _, d in read(path)[1]:
        if k != PVT:
            continue
        itow = struct.unpack_from('<I', d)[0]
        y, mo, dd, hh, mi, ss, valid = struct.unpack_from('<HBBBBBB', d, 4)
        nano, fix, flags, _, _, lon, lat = struct.unpack_from('<iBBBBii', d, 16)
        if valid & 3 != 3 or fix not in (3, 4) or not flags & 1:
            lost += 1
            continue
        t = datetime.datetime(y, mo, dd, hh, mi, min(ss, 59)) + datetime.timedelta(seconds=max(0, ss - 59), microseconds=nano / 1000)
        if start is None:
            start, first = t, itow
        frame = round(((itow - first) % 604800000) / 100)        # 10 Hz; a missing sample leaves a gap in the numbers
        rows.append([frame, t.isoformat(timespec='milliseconds') + 'Z', f'{lat * 1e-7:.7f}', f'{lon * 1e-7:.7f}',
                     f"{struct.unpack_from('<i', d, 60)[0] / 1000:.3f}"])
    if not rows:
        raise SystemExit('No GPS fixes in this recording')
    name = os.path.join(out, f'{system}_{player}_{start:%d%m%Y_%H%M%S}.csv')
    os.makedirs(out, exist_ok=True)
    with open(name, 'w', newline='') as f:
        csv.writer(f).writerows([['Frame', 'Time', 'Latitude', 'Longitude', 'Speed']] + rows)
    gaps = rows[-1][0] + 1 - len(rows)
    print(f'FIFA file: {name}, {len(rows)} samples, {gaps} missing, {lost} without a fix')
    return name, gaps


if __name__ == '__main__':
    names = None
    if sys.argv[1:2] == ['--fifa']:
        if len(sys.argv) < 5:
            raise SystemExit(__doc__)
        names = sys.argv[2:4]
        del sys.argv[1:4]
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.splitext(src)[0] + '_csv'
    convert(src, dst)
    if names:
        fifa(src, dst, *names)
