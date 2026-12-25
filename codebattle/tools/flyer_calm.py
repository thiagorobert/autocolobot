#!/usr/bin/env python3
"""How calmly do the duel's flyers hold their height? (round 42; the duel's version of volcano-arena/tools/flyer_bob.py)

Reads duel logs made with the unit trace (duel_batch.py --trace: one ACTR line per unit every ~0.1 game-s; h = height,
g = the ground under it, my = the program's jet wish) and sorts every moment a winged unit is in the air into

  land    a take-off or landing: the engine's goto() (it flies and lands by itself), a jet wish of -0.9 or lower (the
          programs' "come down here"), less than 3 m over the ground, and LAND_PAD s before and after each of these
  fight   it fires, or it fired / will fire within FIGHT_PAD s, or an armed enemy unit is within FIGHT_R m
  cruise  the rest: on its way, waiting in the air

and prints per group of logs, for the cruise time and for the whole flight:

  swings  direction changes of more than SWING m (default 1) per minute: the height is cut into up and down legs, a
          leg ends where the height has come back SWING m from its extreme (cruise: within each unbroken cruise stretch)
  travel  metres of up and down per minute (the legs' sum)
  sink    the fastest fall over half a second, m/s; >4: the seconds per minute spent falling faster than 4 m/s
  high    the greatest height over the ground or the water

Usage: flyer_calm.py [--by pairing|file|flyer|all] [--types 122,112,132,142] [--series out.csv --pick <log>:<id>] <log or dir>...
"""
import argparse, bisect, glob, os, re, statistics, sys
from collections import defaultdict

RX = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) .*? task=(\S+) .* g=(-?[\d.]+) my=(-?[\d.]+)')
ARMED = {120, 121, 122, 123, 130, 131, 132, 133}
STRAT = {'A': 'Blitz', 'B': 'Hawk', 'C': 'Thieves', 'R': 'Rush', 'W': 'Skyrush'}
WATER = 8.0
SWING = 1.0
FIGHT_R = 45.0
FIGHT_PAD = 3.0
LAND_PAD = 2.0


def legs(hs, swing):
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


def spread(flags, ts, pad):
    """a flag also holds pad s before and after each sample that has it"""
    on = [ts[i] for i, f in enumerate(flags) if f]
    if not on: return flags
    out = list(flags)
    for i, t in enumerate(ts):
        if out[i]: continue
        k = bisect.bisect_left(on, t)
        if (k < len(on) and on[k] - t <= pad) or (k > 0 and t - on[k - 1] <= pad): out[i] = True
    return out


def read(path, types):
    """per flyer: rows (t, h, g, my, task, x, y, team); and the armed units' tracks {id: (team, {t: (x, y)})}"""
    fly = defaultdict(list); armed = {}
    with open(path, errors='replace') as f:
        for line in f:
            if 'ACTR ' not in line: continue
            m = RX.search(line)
            if not m: continue
            t = float(m.group(1)); uid = int(m.group(2)); typ = int(m.group(3)); team = int(m.group(4))
            x = float(m.group(5)); y = float(m.group(6))
            if typ in ARMED: armed.setdefault(uid, (team, {}))[1][round(t, 1)] = (x, y)
            if typ in types: fly[uid].append((t, float(m.group(7)), float(m.group(9)), float(m.group(10)), m.group(8), x, y, team))
    return fly, armed


def classify(rows, uid, armed):
    """-> list of 'ground' | 'land' | 'fight' | 'cruise' per row"""
    ts = [r[0] for r in rows]
    alt = [r[1] - max(r[2], WATER) for r in rows]
    ground = [a <= 1.0 for a in alt]
    land = [ground[i] or alt[i] < 3.0 or rows[i][4] == 'goto' or rows[i][3] <= -0.9 for i in range(len(rows))]
    land = spread(land, ts, LAND_PAD)
    fire = spread([r[4] == 'fire' for r in rows], ts, FIGHT_PAD)
    out = []
    for i, r in enumerate(rows):
        if ground[i]: out.append('ground'); continue
        if land[i]: out.append('land'); continue
        f = fire[i]
        if not f:
            k = round(r[0], 1)
            for oid, (team, tr) in armed.items():
                if oid == uid or team == r[7]: continue
                p = tr.get(k)
                if p and (p[0] - r[5]) ** 2 + (p[1] - r[6]) ** 2 < FIGHT_R ** 2: f = True; break
        out.append('fight' if f else 'cruise')
    return out


def stretch_stats(ts, hs, dt):
    """one unbroken stretch: (seconds, swings, travel, fastest sink, seconds sinking > 4 m/s, fastest climb)"""
    n = len(hs)
    if n < 2: return (n * dt, 0, 0.0, 0.0, 0.0, 0.0)
    lg = legs(hs, SWING)
    k = max(1, round(0.5 / dt)); sink = 0.0; climb = 0.0; fast = 0
    for i in range(n - k):
        v = (hs[i + k] - hs[i]) / (ts[i + k] - ts[i]) if ts[i + k] > ts[i] else 0.0
        sink = max(sink, -v); climb = max(climb, v)
        if v < -4.0: fast += 1
    return (n * dt, max(0, len(lg) - 1), sum(abs(hs[b] - hs[a]) for a, b in lg), sink, fast * dt, climb)


def measure(rows, uid, armed):
    k0 = 0
    while k0 < len(rows) and rows[k0][0] < 1.0 and rows[k0][1] - rows[k0][2] > 50.0: k0 += 1
    rows = rows[k0:]
    if len(rows) < 20: return None
    cls = classify(rows, uid, armed)
    dt = statistics.median(b[0] - a[0] for a, b in zip(rows, rows[1:]))
    res = {c: [0.0, 0, 0.0, 0.0, 0.0, 0.0] for c in ('cruise', 'fight', 'land', 'air')}
    res['high'] = 0.0

    def add(c, i0, i1):
        if c == 'ground' or i1 - i0 < 1: return
        s = stretch_stats([r[0] for r in rows[i0:i1]], [r[1] for r in rows[i0:i1]], dt)
        a = res[c]; a[0] += s[0]; a[1] += s[1]; a[2] += s[2]; a[3] = max(a[3], s[3]); a[4] += s[4]; a[5] = max(a[5], s[5])
    i0 = 0
    for i in range(1, len(rows) + 1):
        if i == len(rows) or cls[i] != cls[i0] or rows[i][0] - rows[i - 1][0] > 3 * dt:
            add(cls[i0], i0, i); i0 = i
    i0 = None                                                    # the whole flight: every stretch off the ground
    for i in range(len(rows) + 1):
        up = i < len(rows) and cls[i] != 'ground'
        if up and i0 is None: i0 = i
        if (not up or (i > 0 and i < len(rows) and rows[i][0] - rows[i - 1][0] > 3 * dt)) and i0 is not None:
            add('air', i0, i); i0 = i if up else None
    for i, r in enumerate(rows):
        if cls[i] != 'ground': res['high'] = max(res['high'], r[1] - max(r[2], WATER))
    return res


def key_of(path, by, uid):
    name = os.path.basename(path)[:-4]
    if by == 'file': return name
    if by == 'flyer': return '%s:%d' % (name, uid)
    if by == 'all': return 'all'
    parts = name.split('-')
    s = parts[-2] if len(parts) >= 3 else '?'
    a, b = (('A', 'B') if s == 'A1' else ('B', 'A') if s == 'B1' else (s[0], s[1])) if len(s) == 2 else ('?', '?')
    m = 'long' if name.startswith('long') else 'short'
    return '%s map, %s v %s' % (m, STRAT.get(a, a), STRAT.get(b, b))


def main():
    global SWING, FIGHT_R, WATER
    ap = argparse.ArgumentParser()
    ap.add_argument('--by', default='pairing'); ap.add_argument('--types', default='122,112,132,142')
    ap.add_argument('--swing', type=float, default=1.0); ap.add_argument('--fight-r', type=float, default=45.0)
    ap.add_argument('--water', type=float, default=8.0)
    ap.add_argument('--series'); ap.add_argument('--pick'); ap.add_argument('--worst', type=int, default=0)
    ap.add_argument('paths', nargs='+')
    a = ap.parse_args()
    SWING = a.swing; FIGHT_R = a.fight_r; WATER = a.water
    types = set(int(x) for x in a.types.split(','))
    logs = []
    for p in a.paths:
        if os.path.isdir(p): logs += sorted(glob.glob(p + '/*.log')) + sorted(glob.glob(p + '/*/*.log'))
        else: logs.append(p)
    groups = defaultdict(list); per = []
    for path in logs:
        fly, armed = read(path, types)
        for uid, rows in sorted(fly.items()):
            if a.series and a.pick == '%s:%d' % (os.path.basename(path)[:-4], uid):
                cls = classify(rows, uid, armed)
                with open(a.series, 'w') as o:
                    o.write('t,h,g,my,state\n')
                    for r, c in zip(rows, cls): o.write('%.2f,%.2f,%.2f,%.2f,%s\n' % (r[0], r[1], r[2], r[3], c))
            r = measure(rows, uid, armed)
            if r is None or r['air'][0] < 2: continue
            groups[key_of(path, a.by, uid)].append(r); groups['ALL'].append(r)
            per.append(('%s:%d' % (os.path.basename(path)[:-4], uid), r))
    hdr = ('group', 'flyers', 'air min', 'cruise min', 'cruise: swings/min', 'travel m/min', 'fastest sink', 's/min over 4 m/s',
           'all flight: swings/min', 'travel m/min', 'fastest sink', 'fight: swings/min', 'highest m')
    print('| ' + ' | '.join(hdr) + ' |'); print('|' + '---|' * len(hdr))
    for g in sorted(groups, key=lambda k: (k == 'ALL', k)):
        rs = groups[g]
        if a.by == 'all' and g == 'all': continue
        S = lambda c, j: sum(r[c][j] for r in rs)
        M = lambda c, j: max(r[c][j] for r in rs)
        pm = lambda c, j: S(c, j) / max(S(c, 0) / 60.0, 1e-9)
        print('| %s | %d | %.1f | %.1f | %.1f | %.0f | %.1f | %.2f | %.1f | %.0f | %.1f | %.1f | %.0f |' % (
            g, len(rs), S('air', 0) / 60, S('cruise', 0) / 60, pm('cruise', 1), pm('cruise', 2), M('cruise', 3), pm('cruise', 4),
            pm('air', 1), pm('air', 2), M('air', 3), pm('fight', 1), max(r['high'] for r in rs)))
    if a.worst:
        print('\nworst cruise stretches (swings, then sink):')
        for name, r in sorted(per, key=lambda nr: (-nr[1]['cruise'][1], -nr[1]['cruise'][3]))[:a.worst]:
            print('  %-32s cruise %5.1f s swings %d sink %.1f m/s (%.1f s over 4) | air %5.1f s swings %d high %.0f' % (
                name, r['cruise'][0], r['cruise'][1], r['cruise'][3], r['cruise'][4], r['air'][0], r['air'][1], r['high']))


main()
