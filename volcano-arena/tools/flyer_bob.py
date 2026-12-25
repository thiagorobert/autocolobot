#!/usr/bin/env python3
"""How much does a flyer go up and down? (round 41)

Reads game logs made with COLOBOT_UNITTRACE=1 (ACTR lines, one per unit every ~0.1 game-s: h = height, g = the
ground under it, both in metres on the map's own scale; my = its jet() wish) and prints, per flyer and per log:

  fly_s     game-s in the air (more than 1 m over the ground or the water; the first sample, taken before the level has set the unit down, is left out)
  water%    share of that over water (ground under it below the water level)
  h         lowest / median / highest height over the water level
  swings    direction changes of more than SWING m (default 1) per minute of flight: the height is cut into
            up and down legs, a leg ends where the height has come back SWING m from its extreme
  travel    metres of up and down per minute of flight (sum of |dh| of those legs)
  climb/sink fastest rise and fall, m/s, over half a second
  by cause  the legs sorted by what the ground under the flyer did during the leg:
            floor    over water, and the sea floor moved the same way by at least half the leg
            terrain  over land, and the ground moved the same way by at least half the leg
            control  neither: the flyer moved on its own (its height rule, a fight, a take-off or landing)
            as legs per minute / metres per minute

Usage: flyer_bob.py [--water 8] [--swing 1] [--types 122,105] [--from t] [--to t] [--tsv out] [--series out.csv] <log>...
       (122 = the volcano's WingedShooter; --series writes t,h,g,my of the first flyer of the first log)
"""
import argparse, re, statistics, sys

RX = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) .* g=(-?[\d.]+) my=(-?[\d.]+)')


def legs(ts, hs, swing):
    """zigzag: [(i0, i1)] index pairs of legs whose size is >= swing"""
    out = []
    if len(hs) < 2: return out
    piv = 0; ext = 0; d = 0
    for i in range(1, len(hs)):
        if d == 0:
            if abs(hs[i] - hs[piv]) >= swing:
                d = 1 if hs[i] > hs[piv] else -1; ext = i
        elif (hs[i] - hs[ext]) * d > 0:
            ext = i
        elif (hs[ext] - hs[i]) * d >= swing:
            out.append((piv, ext)); piv = ext; ext = i; d = -d
    if d != 0 and ext != piv: out.append((piv, ext))
    return out


def measure(rows, water, swing):
    # rows: (t, h, g, my) in flight order; split into stretches in the air
    k0 = 0
    while k0 < len(rows) and rows[k0][0] < 1.0 and rows[k0][1] - rows[k0][2] > 50.0: k0 += 1   # the level sets its units down from the sky
    rows = rows[k0:]
    air = [r for r in rows if r[1] - max(r[2], water) > 1.0]
    if len(air) < 20: return None
    ts = [r[0] for r in air]; hs = [r[1] for r in air]; gs = [r[2] for r in air]
    dt = statistics.median(b - a for a, b in zip(ts, ts[1:]))
    fly = len(air) * dt
    res = {'fly_s': fly, 'water': sum(1 for g in gs if g < water) / len(gs),
           'hmin': min(hs) - water, 'hmed': statistics.median(hs) - water, 'hmax': max(hs) - water}
    k = max(1, round(0.5 / dt)); best_up = best_dn = 0.0
    for i in range(len(hs) - k):
        if ts[i + k] - ts[i] > 0.5 + 3 * dt or ts[i + k] <= ts[i]: continue      # a gap (landed in between) or a restart
        v = (hs[i + k] - hs[i]) / (ts[i + k] - ts[i])
        best_up = max(best_up, v); best_dn = min(best_dn, v)
    res['climb'] = best_up; res['sink'] = -best_dn
    cause = {'floor': [0, 0.0], 'terrain': [0, 0.0], 'control': [0, 0.0]}
    n = 0; trav = 0.0
    for a, b in legs(ts, hs, swing):
        dh = hs[b] - hs[a]; dg = gs[b] - gs[a]
        wet = sum(1 for g in gs[a:b + 1] if g < water) * 2 > (b - a + 1)
        if dg * dh > 0 and abs(dg) >= 0.5 * abs(dh): c = 'floor' if wet else 'terrain'
        else: c = 'control'
        cause[c][0] += 1; cause[c][1] += abs(dh); n += 1; trav += abs(dh)
    m = fly / 60.0
    res['swings'] = max(0, n - 1) / m if n else 0.0
    res['legs'] = n; res['travel'] = trav / m
    for c in cause: res[c + '_n'] = cause[c][0] / m; res[c + '_m'] = cause[c][1] / m
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--water', type=float, default=8.0); ap.add_argument('--swing', type=float, default=1.0)
    ap.add_argument('--types', default='122'); ap.add_argument('--from', dest='t0', type=float, default=0.0)
    ap.add_argument('--to', dest='t1', type=float, default=1e9); ap.add_argument('--tsv'); ap.add_argument('--series')
    ap.add_argument('--team', type=int, default=None)
    ap.add_argument('logs', nargs='+')
    a = ap.parse_args()
    types = set(int(x) for x in a.types.split(','))
    allres = []; first = True
    print('%-34s %5s %6s %6s %16s %7s %7s %6s %6s  %s' % ('log:id', 'fly_s', 'water%', 'swings', 'h min/med/max', 'travel', 'climb', 'sink', 'legs', 'legs/min, m/min by cause: floor | terrain | control'))
    for path in a.logs:
        per = {}
        with open(path, errors='replace') as f:
            for line in f:
                if 'ACTR ' not in line: continue
                m = RX.search(line)
                if not m or int(m.group(3)) not in types: continue
                if a.team is not None and int(m.group(4)) != a.team: continue
                t = float(m.group(1))
                if t < a.t0 or t > a.t1: continue
                per.setdefault(int(m.group(2)), []).append((t, float(m.group(7)), float(m.group(8)), float(m.group(9))))
        name = '/'.join(path.split('/')[-2:]).replace('/game.log', '')
        for uid, rows in sorted(per.items()):
            if first and a.series:
                with open(a.series, 'w') as o:
                    o.write('t,h,g,my\n')
                    for r in rows: o.write('%.2f,%.2f,%.2f,%.2f\n' % r)
                first = False
            r = measure(rows, a.water, a.swing)
            if r is None: continue
            r['name'] = '%s:%d' % (name, uid); allres.append(r)
            print('%-34s %5.0f %6.0f %6.1f %5.1f/%5.1f/%5.1f %7.1f %7.1f %6.1f %6d  %4.1f %5.1f | %4.1f %5.1f | %4.1f %5.1f' % (
                r['name'][-34:], r['fly_s'], 100 * r['water'], r['swings'], r['hmin'], r['hmed'], r['hmax'], r['travel'], r['climb'], r['sink'], r['legs'],
                r['floor_n'], r['floor_m'], r['terrain_n'], r['terrain_m'], r['control_n'], r['control_m']))
    if len(allres) > 1:
        tot = sum(r['fly_s'] for r in allres) / 60.0
        w = lambda k: sum(r[k] * r['fly_s'] for r in allres) / (tot * 60.0)
        print('%-34s %5.0f %6.0f %6.1f %5.1f/%5.1f/%5.1f %7.1f %7.1f %6.1f %6d  %4.1f %5.1f | %4.1f %5.1f | %4.1f %5.1f' % (
            'ALL (%d flyers, time-weighted)' % len(allres), tot * 60, 100 * w('water'), w('swings'), min(r['hmin'] for r in allres),
            statistics.median(r['hmed'] for r in allres), max(r['hmax'] for r in allres), w('travel'), max(r['climb'] for r in allres),
            max(r['sink'] for r in allres), sum(r['legs'] for r in allres), w('floor_n'), w('floor_m'), w('terrain_n'), w('terrain_m'), w('control_n'), w('control_m')))
    if a.tsv:
        keys = ['name', 'fly_s', 'water', 'swings', 'hmin', 'hmed', 'hmax', 'travel', 'climb', 'sink', 'legs', 'floor_n', 'floor_m', 'terrain_n', 'terrain_m', 'control_n', 'control_m']
        with open(a.tsv, 'w') as o:
            o.write('\t'.join(keys) + '\n')
            for r in allres: o.write('\t'.join(str(round(r[k], 3)) if k != 'name' else r[k] for k in keys) + '\n')


main()
