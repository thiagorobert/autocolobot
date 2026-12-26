#!/usr/bin/env python3
"""The builder under fire, and what a base makes (round 47; logs with COLOBOT_UNITTRACE=1 from an engine whose ACTR
lines carry sh=, and COLOBOT_KILLLOG=1 for who shot whom).

  builder.py <log or dir> [...] [--list] [--by strategy]

Under fire = an episode in which the builder's shield falls (samples every 0.1 s; two falls less than 3 s apart are one
episode). Per episode: how long, how much shield, what the builder was doing at the first hit (the trace's task and
load), when it got away ("left" = 6 m from where the first hit found it, s after that hit), whether it was lost in it,
and the nearest armed enemy with a cell at the first hit (kind, distance).
Economy per team and game-minute (while the game runs): Titanium made (new Titanium items on the team's side of the
river), cells made (new cells there), from the once-a-second ACOB lines; items already there at the start don't count.
Flight: the seconds between the programs' "grabber flees" and "grabber flee end" lines.
"""
import re, sys, os, collections, statistics

ARMED = {120: 'wheeled', 121: 'tracked', 122: 'flyer', 123: 'legged', 201: 'phazer'}
GRAB = (110, 111, 112, 113)
RX = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) a=-?\d+ '
                r'mot=(-?[\d.]+),(-?[\d.]+) v=(-?[\d.]+) task=(\S+) ph=\d+ try=\d+ pp=\d+/\d+ coll=\d load=(\d+)'
                r' g=(-?[\d.]+) my=(-?[\d.]+) e=(-?[\d.]+)(?: sh=(-?[\d.]+))?')
RO = re.compile(r'ACOB t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+)')
RK = re.compile(r'ACKILL t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) by=(\d+) bytype=(\d+) byteam=(\d+)')
RT = re.compile(r'CBTEAM team=(\d+) side=(\w+) strategy=(\w+)')
RF = re.compile(r'time: ([\d.]+), msg: \w+ team=(\d) grabber (flees|flee end)')
RR = re.compile(r'CBRESULT winner=(\d) .* t=([\d.]+)')

def scan(path):
    b = collections.defaultdict(list)          # builder id -> samples (t, x, y, task, load, sh, v)
    bteam = {}
    armed = collections.defaultdict(dict)      # int(t) -> id -> (team, type, x, y, e)
    items = {}                                 # id -> (type, team side)
    t0items = set()
    kills = {}; strat = {}; flee = collections.defaultdict(float); fstart = {}; nflee = collections.Counter()
    end = None; winner = 0
    for line in open(path, errors='replace'):
        if 'ACTR' in line:
            m = RX.search(line)
            if not m: continue
            ty = int(m.group(3))
            if ty in GRAB:
                i = int(m.group(2)); bteam[i] = int(m.group(4))
                b[i].append((float(m.group(1)), float(m.group(5)), float(m.group(6)), m.group(11), int(m.group(12)),
                             float(m.group(16)) if m.group(16) else None, abs(float(m.group(10)))))
            elif ty in ARMED:
                t = float(m.group(1))
                armed[int(t)][int(m.group(2))] = (int(m.group(4)), ty, float(m.group(5)), float(m.group(6)), float(m.group(15)))
        elif 'ACOB' in line:
            m = RO.search(line)
            if not m: continue
            ty = int(m.group(3))
            if ty not in (33, 34): continue
            i = int(m.group(2)); t = float(m.group(1))
            if t < 2: t0items.add(i)
            if i not in items: items[i] = (ty, 1 if float(m.group(6)) < 0 else 2, t)
        elif 'ACKILL' in line:
            m = RK.search(line)
            if m: kills[int(m.group(2))] = (float(m.group(1)), int(m.group(6)))
        elif 'msg: ' in line:
            m = RT.search(line)
            if m: strat[int(m.group(1))] = m.group(3); continue
            m = RF.search(line)
            if m:
                tm = int(m.group(2)); t = float(m.group(1))
                if m.group(3) == 'flees': fstart[tm] = t; nflee[tm] += 1
                elif tm in fstart: flee[tm] += t - fstart.pop(tm)
                continue
            m = RR.search(line)
            if m: winner = int(m.group(1)); end = float(m.group(2))
    if end is None: end = max((s[-1][0] for s in b.values()), default=0)
    for tm, t in fstart.items(): flee[tm] += max(0, end - t)
    return dict(b=b, bteam=bteam, armed=armed, items=items, t0=t0items, kills=kills, strat=strat, flee=flee, nflee=nflee, end=end, winner=winner)

def episodes(g):
    out = []
    for i, s in g['b'].items():
        tm = g['bteam'][i]
        if tm not in (1, 2) or s[0][5] is None: continue
        lost = g['kills'].get(i)
        last = s[-1][0]
        dead = lost is not None or last < g['end'] - 3
        cur = None
        for k in range(1, len(s)):
            if s[k][5] < s[k - 1][5] - 0.0005:
                if cur and s[k][0] - cur['t1'] < 3: cur['t1'] = s[k][0]; cur['k1'] = k
                else:
                    if cur: out.append(cur)
                    cur = dict(id=i, team=tm, t0=s[k][0], t1=s[k][0], k0=k, k1=k, sh0=s[k - 1][5])
        if cur: out.append(cur)
        for e in [e for e in out if e['id'] == i and 'dur' not in e]:
            k0, k1 = e['k0'], e['k1']
            e['dur'] = e['t1'] - e['t0']; e['dsh'] = e['sh0'] - s[k1][5]
            e['task'] = s[k0][3]; e['load'] = s[k0][4]
            e['died'] = dead and last - e['t1'] < 1.5
            e['killer'] = ARMED.get(lost[1], 'other') if (e['died'] and lost) else None
            x0, y0 = s[k0][1], s[k0][2]
            e['left'] = None
            for k in range(k0, min(len(s), k1 + 30)):
                if (s[k][1] - x0) ** 2 + (s[k][2] - y0) ** 2 > 36: e['left'] = s[k][0] - e['t0']; break
            # seconds of the episode spent in build(), and standing (not driving)
            e['in_build'] = sum(0.1 for k in range(k0, k1 + 1) if s[k][3] == 'build')
            e['still'] = sum(0.1 for k in range(k0, k1 + 1) if s[k][6] < 0.5)
            en = [(((a[2] - x0) ** 2 + (a[3] - y0) ** 2) ** 0.5, ARMED[a[1]]) for a in g['armed'].get(int(e['t0']), {}).values() if a[0] != tm and a[0] in (1, 2) and a[4] > 0]
            e['gun'] = min(en) if en else None
            e['strat'] = g['strat'].get(tm, '?')
    return out

def main():
    a = sys.argv[1:]; lst = '--list' in a; by = '--by' in a
    paths = []
    for p in a:
        if p.startswith('--') or p == 'strategy': continue
        if os.path.isdir(p):
            for d, _, fs in os.walk(p): paths += [os.path.join(d, f) for f in sorted(fs) if f.endswith('.log')]
        else: paths.append(p)
    E = []; G = 0; mins = 0; eco = collections.defaultdict(lambda: [0, 0, 0.0, 0.0, 0, 0, 0])   # strat -> ti, cells, minutes, flee s, flights, builders lost, team-games
    for p in sorted(paths):
        g = scan(p)
        if not g['b']: continue
        G += 1; mins += g['end'] / 60
        ep = episodes(g)
        for e in ep: e['game'] = os.path.basename(p)[:-4]
        E += ep
        for tm in (1, 2):
            st = g['strat'].get(tm, '?') if by else 'all'
            c = eco[st]
            c[0] += sum(1 for i, (ty, side, t) in g['items'].items() if ty == 33 and side == tm and i not in g['t0'])
            c[1] += sum(1 for i, (ty, side, t) in g['items'].items() if ty == 34 and side == tm and i not in g['t0'])
            c[2] += g['end'] / 60; c[3] += g['flee'].get(tm, 0); c[4] += g['nflee'].get(tm, 0); c[6] += 1
            c[5] += sum(1 for i, s in g['b'].items() if g['bteam'][i] == tm and (i in g['kills'] or s[-1][0] < g['end'] - 3))
    if not G: print('no traced games'); return
    print(f"games {G}, {mins:.0f} game-minutes")
    print("| Teams | Titanium per minute | Cells per minute | Builders lost per game | Flights per game | Seconds in flight per game | Team-games |\n|---|---|---|---|---|---|---|")
    for st in sorted(eco):
        c = eco[st]
        print(f"| {st} | {c[0] / c[2]:.2f} | {c[1] / c[2]:.2f} | {c[5] / c[6] * (2 if st == 'all' else 1):.2f} | {c[4] / c[6] * (2 if st == 'all' else 1):.2f} | {c[3] / c[6] * (2 if st == 'all' else 1):.1f} | {c[6]} |")
    died = [e for e in E if e['died']]
    print(f"\nepisodes under fire: {len(E)} ({len(E) / G:.2f} a game); the builder was lost in {len(died)} ({100 * len(died) / max(1, len(E)):.0f} %)")
    def med(v): return statistics.median(v) if v else float('nan')
    print(f"  lost: median {med([e['dur'] for e in died]):.1f} s from the first hit to the end; survived: median {med([e['dur'] for e in E if not e['died']]):.1f} s, shield lost {med([e['dsh'] for e in E if not e['died']]) * 100:.0f} points")
    for name, sel in (('all', E), ('lost', died)):
        c = collections.Counter(e['task'] for e in sel)
        print(f"  doing at the first hit ({name}): " + ', '.join(f"{k} {v}" for k, v in c.most_common()))
    left = [e for e in E if e['left'] is not None]
    print(f"  got 6 m away during the episode or 3 s after: {len(left)} of {len(E)} (median {med([e['left'] for e in left]):.1f} s after the first hit); of the lost {sum(1 for e in died if e['left'] is not None)} of {len(died)}")
    print(f"  seconds under fire inside build(): {sum(e['in_build'] for e in E):.0f} ({sum(1 for e in E if e['in_build'] > 0)} episodes, {sum(1 for e in died if e['in_build'] > 0)} of them lost); standing still under fire: {sum(e['still'] for e in E):.0f} s of {sum(e['dur'] for e in E):.0f}")
    print("  shot by: " + ', '.join(f"{k} {v}" for k, v in collections.Counter(e['killer'] or '?' for e in died).most_common()))
    print("  nearest gun at the first hit: " + ', '.join(f"{k} {v}" for k, v in collections.Counter((e['gun'][1] + (' <30 m' if e['gun'][0] < 30 else ' 30-50 m' if e['gun'][0] < 50 else ' >50 m')) if e['gun'] else 'none' for e in E).most_common()))
    if lst:
        for e in sorted(E, key=lambda e: -e['dur'])[:60]:
            print(f"  {e['game']} team {e['team']} ({e['strat']}) t={e['t0']:.0f}-{e['t1']:.0f} {e['dur']:.1f} s shield -{e['dsh'] * 100:.0f} task={e['task']} load={e['load']} left={e['left']} build={e['in_build']:.1f} still={e['still']:.1f} gun={e['gun']} {'LOST to ' + str(e['killer']) if e['died'] else ''}")

if __name__ == '__main__':
    main()
