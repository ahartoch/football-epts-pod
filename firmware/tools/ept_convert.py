#!/usr/bin/env python3
"""Turns a pod recording (.EPT) into CSV files. Python 3 only, no packages needed.

    python3 ept_convert.py S00001.EPT [output_folder]
    python3 ept_convert.py --fifa SYSTEMNAME PLAYERID S00001.EPT [output_folder]

The second form also writes the position and speed file asked for in the FIFA EPTS Test Manual (May 2025, 3.1).

Writes imu.csv, highg.csv, mag.csv, gnss.csv, heart.csv (with a paired strap) and status.csv with the unit's calibration applied, in pod
axes: +X right, +Y towards the LED end, +Z out of the LED face. Damaged blocks are skipped and reported.

gnss.csv keeps every raw value and adds: reject (why a sample must not be used, empty = good), speed_clean_mps and accel_mps2
(empty where there is no trustworthy value). quality.json says whether the session can be trusted, and why not.
"""
import csv, datetime, json, math, os, statistics, struct, sys, zlib

HEADER, BLOCK = 512, 4096
IMU, HIGHG, MAG, PVT, DOP, PPS, STATUS, HR, RF, SAT, GNSSVER = range(1, 12)

# Starting points, to be tuned against a reference on the first pods. sats, h_acc and speed_acc are also in main/ep_ubx.h.
LIMITS = dict(
    min_sats=6, max_h_acc=5.0, max_speed_acc=1.0, max_hdop=2.0,
    max_speed=12.0,             # m/s; faster than any footballer
    spike=1.5,                  # m/s away from the median of the 5 samples around it
    max_gap=0.5,                # s; longer gaps stay empty and are never bridged
    cutoff_hz=1.0,              # 2nd-order Butterworth, the filter the FIFA EPTS manual applies to speed
    still_g=0.03, still_dps=15.0,   # body at rest: spread of acceleration, mean rotation speed, over one second
    still_speed=0.5,            # m/s; slower than this with the body at rest counts as standing
    moving_speed=2.0)           # m/s; faster than this with the body at rest is a false speed
SPRINT = dict(over=7.0, min_s=1.0, end=7.0)     # m/s
EFFORT = dict(over=3.0, min_s=0.5, end=0.0)     # m/s2; one effort lasts until the player stops speeding up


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
    gain = h[212:215] if struct.unpack_from('<H', h, 48)[0] >= 168 else b''      # already applied inside the sensor
    cal['gyro_gain_percent'] = [round((g - 128 if g & 64 else g) * 12.5 / 64, 2) for g in gain] or None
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


def pvt_utc(d):
    """UTC of a position message in Unix seconds, or None while the receiver does not know the time."""
    y, mo, dd, hh, mi, ss, valid = struct.unpack_from('<HBBBBBB', d, 4)
    if valid & 3 != 3:
        return None
    return datetime.datetime(y, mo, dd, hh, mi, min(ss, 59), tzinfo=datetime.timezone.utc).timestamp() \
        + max(0, ss - 59) + struct.unpack_from('<i', d, 16)[0] * 1e-9


def low_pass(x, cutoff, hz):
    """2nd-order Butterworth run forwards and backwards, so peaks are not delayed."""
    k = 1 / math.tan(math.pi * cutoff / hz)
    n = k * k + math.sqrt(2) * k + 1
    a1, a2 = 2 * (1 - k * k) / n, (k * k - math.sqrt(2) * k + 1) / n
    p = min(int(3 * hz / cutoff), len(x) - 1)
    y = [2 * x[0] - x[i] for i in range(p, 0, -1)] + list(x) + [2 * x[-1] - x[-1 - i] for i in range(1, p + 1)]
    for _ in range(2):
        x1 = x2 = y1 = y2 = y[0]
        o = []
        for v in y:
            w = (v + 2 * x1 + x2) / n - a1 * y1 - a2 * y2
            x2, x1, y2, y1 = x1, v, y1, w
            o.append(w)
        y = o[::-1]
    return y[p:p + len(x)]


def check_gnss(epochs, still, hz=10):
    """epochs: dicts with i (sample number, gaps left out), fix_ok, sats, h_acc, speed_acc, hdop (or None), speed, second.
    still(second): True, False or None (no motion data). Returns ({i: reason}, {i: clean speed}, {i: acceleration})."""
    L, reject = LIMITS, {}
    for e in epochs:
        why = ('no fix' if not e['fix_ok'] else 'few satellites' if e['sats'] < L['min_sats']
               else 'position error' if e['h_acc'] > L['max_h_acc'] else 'speed error' if e['speed_acc'] > L['max_speed_acc']
               else 'hdop' if e['hdop'] is not None and e['hdop'] > L['max_hdop'] else 'impossible speed' if e['speed'] > L['max_speed']
               else 'body at rest' if e['speed'] > L['moving_speed'] and still(e['second']) else '')
        if why:
            reject[e['i']] = why
    good = {e['i']: e['speed'] for e in epochs if e['i'] not in reject}
    for i, v in list(good.items()):
        near = [good[j] for j in range(i - 2, i + 3) if j in good]
        if len(near) >= 3 and abs(v - statistics.median(near)) > L['spike']:
            reject[i] = 'spike'
    keep = sorted(i for i in good if i not in reject)
    runs = []
    for i in keep:
        if runs and i - runs[-1][-1] <= L['max_gap'] * hz + 1e-9:
            runs[-1].append(i)
        else:
            runs.append([i])
    seconds = {e['i']: e['second'] for e in epochs}
    clean, accel = {}, {}
    for r in runs:
        if len(r) < hz:                       # under a second of data: too short to filter or trust
            continue
        x = []
        for a, b in zip(r, r[1:]):            # short gaps are bridged with a straight line
            x += [good[a] + (good[b] - good[a]) * k / (b - a) for k in range(b - a)]
        y = [max(0.0, v) for v in low_pass(x + [good[r[-1]]], L['cutoff_hz'], hz)]
        for k in range(1, len(y) - 1):
            accel[r[0] + k] = (y[k + 1] - y[k - 1]) * hz / 2
        for k, v in enumerate(y):
            i = r[0] + k
            rest = v < L['still_speed'] and i in seconds and still(seconds[i])
            clean[i] = 0.0 if rest else v
            if rest and i in accel:
                accel[i] = 0.0
    return reject, clean, accel


def efforts(values, over, min_s, end, hz=10):
    """Count stretches above a limit. It must be held for min_s, and the next one can only start after falling to end.
    A gap in the data ends the stretch, so nothing is counted across missing data."""
    count, held, open_, last = 0, 0, False, None
    for i in sorted(values):
        if last is not None and i != last + 1:
            held, open_ = 0, False
        last, v = i, values[i]
        held = held + 1 if v > over else 0
        if not open_ and held >= round(min_s * hz):
            count, open_ = count + 1, True
        elif open_ and v <= end:
            open_ = False
    return count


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
    body, clipped = {}, dict(accel=0, gyro=0, highg=0)      # body: per second of pod time, sums for the at-rest test

    def imu_rows():
        for times, (_, n, d) in zip(smooth_times([x[:2] for x in b], info['rates'][0]), b):
            raw_t = struct.unpack_from('<h', d)[0]
            temp = None if raw_t == -32768 else raw_t / 512 + 23
            for i, t in enumerate(times):
                ax, ay, az, gx, gy, gz = struct.unpack_from('<6h', d, 2 + 12 * i)
                clipped['accel'] += max(ax, ay, az) >= 32760 or min(ax, ay, az) <= -32760
                clipped['gyro'] += max(gx, gy, gz) >= 32760 or min(gx, gy, gz) <= -32760
                a = [-ax / 2048, -ay / 2048, az / 2048]     # U8 on the front, turned 90 degrees (same as ep_cal_raw_to_pod)
                g = [-gx / 16.384, -gy / 16.384, gz / 16.384]
                a = mat(c['a_mat'], [a[j] - c['a_bias'][j] for j in range(3)])
                dt = 0 if temp is None else temp - c['g_temp']
                g = [g[j] - c['g_bias'][j] - c['g_slope'][j] * dt for j in range(3)]
                m, s = math.hypot(*a), body.setdefault(int(t), [0, 0.0, 0.0, 0.0])
                s[0] += 1; s[1] += m; s[2] += m * m; s[3] += math.hypot(*g)
                yield stamp(t) + [f'{v:.5f}' for v in a] + [f'{v:.4f}' for v in g] + ['' if temp is None else f'{temp:.1f}']
    counts['imu'] = table('imu.csv', ['ax_g', 'ay_g', 'az_g', 'gx_dps', 'gy_dps', 'gz_dps', 'temp_c'], imu_rows())

    def highg_rows():
        for k, t, d in rec:
            if k != HIGHG:
                continue
            span, n = struct.unpack_from('<I', d)[0] * 1e-6, (len(d) - 4) // 6
            for i in range(n):
                x, y, z = struct.unpack_from('<3h', d, 4 + 6 * i)
                clipped['highg'] += max(x, y, z) >> 4 >= 2040 or min(x, y, z) >> 4 <= -2040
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

    def still(second):
        n, s, sq, turn = body.get(second, (0, 0, 0, 0))
        if n < info['rates'][0] / 2:
            return None
        return math.sqrt(max(0, sq / n - (s / n) ** 2)) < LIMITS['still_g'] and turn / n < LIMITS['still_dps']

    dops = {struct.unpack_from('<I', d)[0]: struct.unpack_from('<7H', d, 4) for k, _, d in rec if k == DOP}

    # A position message arrives tens of ms after the moment it describes. Put it at that moment, so it lines up with the motion data.
    hz, pvts, epochs, itow0 = info['rates'][3] or 10, [], [], None
    for k, t, d in rec:
        if k != PVT or len(d) != 92:
            continue
        t, u, itow = t * 1e-6, pvt_utc(d), struct.unpack_from('<I', d)[0]
        if u is not None and offset and abs(u - t - offset(t)) < 2:      # otherwise the arrival time is all there is
            t = u - offset(t)
        itow0 = itow if itow0 is None else itow0
        i, dop = round((itow - itow0) % 604800000 * hz / 1000), dops.get(itow)
        pvts.append((i, t, d))
        epochs.append(dict(i=i, second=int(t), fix_ok=d[20] == 3 and d[21] & 1 and not d[78] & 1, sats=d[23],
                           h_acc=struct.unpack_from('<I', d, 40)[0] / 1000, speed_acc=struct.unpack_from('<I', d, 68)[0] / 1000,
                           speed=struct.unpack_from('<i', d, 60)[0] / 1000, hdop=dop[4] / 100 if dop else None))
    reject, clean, accel = check_gnss(epochs, still, hz)

    def gnss_rows():
        for i, t, d in pvts:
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
            yield stamp(t) + [u, fix if flags & 1 else 0, sv, f'{lat * 1e-7:.7f}', f'{lon * 1e-7:.7f}', f'{msl / 1000:.3f}',
                                     f'{gs / 1000:.3f}', f'{head * 1e-5:.2f}', f'{vn / 1000:.3f}', f'{ve / 1000:.3f}', f'{vd / 1000:.3f}',
                                     f'{hacc / 1000:.3f}', f'{vacc / 1000:.3f}', f'{sacc / 1000:.3f}'] + q + [
                                     reject.get(i, ''), f'{clean[i]:.3f}' if i in clean else '', f'{accel[i]:.3f}' if i in accel else '']
    counts['gnss'] = table('gnss.csv', ['utc', 'fix', 'satellites', 'lat', 'lon', 'height_m', 'speed_mps', 'heading_deg', 'vel_n', 'vel_e',
                                        'vel_d', 'h_acc_m', 'v_acc_m', 'speed_acc_mps', 'hdop', 'vdop', 'pdop', 'reject', 'speed_clean_mps', 'accel_mps2'], gnss_rows())
    hr = [(t, heart(d)) for k, t, d in rec if k == HR]
    hr = [(t, h) for t, h in hr if h]
    if hr:
        counts['heart'] = table('heart.csv', ['heart_rate_bpm', 'skin_contact', 'beat_intervals_ms'],
                                (stamp(t * 1e-6) + [h[0], h[1], ' '.join(f'{v:.0f}' for v in h[2])] for t, h in hr))
    st = [(t, struct.unpack('<HHIIII', d)) for k, t, d in rec if k == STATUS]
    table('status.csv', ['battery_v', 'imu_overflows', 'highg_overruns', 'dropped_records', 'bus_errors', 'gnss_bad_checksums'],
          (stamp(t * 1e-6) + [s[0] / 1000] + list(s[1:]) for t, s in st))

    q = quality(info, rec, epochs, reject, clean, accel, body, still, clipped, st[-1][1] if st else None, hz)
    with open(os.path.join(out, 'quality.json'), 'w') as f:
        json.dump(q, f, indent=2)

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
    print(f"  GPS data: {q['gps']}. Motion data: {q['motion']}.")
    for r in q['reasons']:
        print('   -', r)
    return info, counts


def quality(info, rec, epochs, reject, clean, accel, body, still, clipped, status, hz):
    """The verdict on a session: can its numbers be shown to a coach?"""
    why, med = [], lambda v: round(statistics.median(v), 2) if v else None
    first = next((e['i'] for e in epochs if e['i'] in clean), None)
    q = dict(session=info['session'], firmware=info['firmware'], limits=LIMITS)
    if first is None:
        usable, longest = 0.0, None
        why.append('no usable GPS data')
    else:
        last = epochs[-1]['i']
        usable = 100 * sum(1 for i in clean if i <= last) / (last - first + 1)
        idx = sorted(clean) + [last + 1]
        longest = max([b - a - 1 for a, b in zip(idx, idx[1:])]) / hz
        if usable < 98:
            why.append(f'{100 - usable:.1f}% of the GPS data after the first good fix is missing or rejected')
        if longest > 5:
            why.append(f'longest stretch without usable GPS: {longest:.1f} s')
    counts = {}
    for r in reject.values():
        counts[r] = counts.get(r, 0) + 1
    good = [e for e in epochs if e['i'] in clean and e['i'] not in reject]
    cno = []
    for k, _, d in rec:
        if k == SAT and len(d) >= 8 + 12 * d[5]:
            used = [d[10 + 12 * n] for n in range(d[5]) if d[16 + 12 * n] & 8]
            if used:
                cno.append(statistics.fmean(used))
    jam = [max((d[5 + 24 * n] & 3 for n in range(d[1])), default=0) for k, _, d in rec if k == RF and len(d) >= 4 + 24 * d[1]]
    if sum(j >= 2 for j in jam):
        why.append(f'radio interference reported in {sum(j >= 2 for j in jam)} of {len(jam)} checks')
    ver = next((d for k, _, d in rec if k == GNSSVER), b'')
    text = lambda x: x.split(b'\0')[0].decode('ascii', 'replace')
    q.update(gps_usable_percent=round(usable, 1), gps_longest_gap_s=longest, gps_rejected=counts,
             first_usable_gps_s=None if first is None else round((first - epochs[0]['i']) / hz, 1),
             median_satellites=med([e['sats'] for e in good]), median_hdop=med([e['hdop'] for e in good if e['hdop'] is not None]),
             median_h_acc_m=med([e['h_acc'] for e in good]), median_speed_acc_mps=med([e['speed_acc'] for e in good]),
             median_signal_dbhz=med(cno), receiver=[text(ver[:30])] + [text(ver[i:i + 30]) for i in range(40, len(ver), 30)] if ver else None)

    motion = 'good'
    names = [n for i, n in enumerate(('accelerometer', 'gyro', 'magnetometer', 'high-g')) if not info['cal']['flags'] >> i & 1]
    if names:
        motion = 'check'
        why.append('not calibrated: ' + ', '.join(names))
    rest = [s[1] / s[0] for sec, s in body.items() if still(sec)]
    if rest and abs(statistics.median(rest) - 1) > 0.03:
        motion = 'check'
        why.append(f'at rest the accelerometer reads {statistics.median(rest):.3f} g instead of 1 g: calibrate again')
    if clipped['accel'] or clipped['gyro'] or clipped['highg']:
        why.append('sensor at the end of its range, so the true peak is higher: ' + ', '.join(f'{n} {v} samples' for n, v in clipped.items() if v))
    if not body:
        motion = 'do not use'
        why.append('no motion data')
    elif (status and (status[1] or status[3] or status[4])) or info['bad_blocks'] or info['missing_blocks']:
        motion = 'check'
        why.append('motion or other samples were lost; totals will be low')
    q.update(gyro_gain_percent=info['cal']['gyro_gain_percent'], rest_g=round(statistics.median(rest), 4) if rest else None, clipped=clipped)
    q['gps'] = 'good' if usable >= 98 and (longest or 0) <= 5 and not sum(j >= 2 for j in jam) else 'check' if usable >= 90 else 'do not use'
    q['motion'], q['reasons'] = motion, why
    # The numbers most easily spoiled by bad GPS, worked out from the checked data only
    q['checked'] = dict(distance_m=round(sum(clean.values()) / hz, 1), top_speed_mps=round(max(clean.values()), 2) if clean else None,
                        sprints=efforts(clean, **SPRINT, hz=hz), accelerations=efforts(accel, **EFFORT, hz=hz),
                        decelerations=efforts({i: -a for i, a in accel.items()}, **EFFORT, hz=hz),
                        rules=dict(sprint=SPRINT, acceleration=EFFORT))
    return q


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
