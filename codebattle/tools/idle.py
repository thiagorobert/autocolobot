#!/usr/bin/env python3
"""Fighters that stand around: finished armed units without a cell, with an empty cell, or with a cell and no job.
(round 44; needs logs made with COLOBOT_UNITTRACE=1 on an engine whose ACTR lines carry e= and that writes ACOB lines)

  idle.py <log or dir> [...] [--list] [--min 30] [--by team]

Per armed unit (WheeledShooter, TrackedShooter, WingedShooter, LeggedShooter, PhazerShooter), from the unit trace:
  nocell  no cell in its slot (e=-1). "new" = from the moment it left the factory; "robbed" = it had one before.
  empty   a cell under 5 % and the unit does not move, for 5 s or more
  nojob   a cell of 5 % or more, motors off, no task but wait(), on the ground, within 1 m for more than --min s.
          "charging" when the cell gained 5 points or more in that time (on a PowerStation), else "waiting".
For every nocell second the base's state is read from the ACOB lines (buildings, ore, Titanium and cells within 45 m of
the team's home, once a game-s) and the builder's trace, in this order:
  builder gone | no factory or plant | cell ready (a charged cell lies loose or in the plant, or is in the builder's claw)
  | cell being made | Titanium there, plant empty | ore only | nothing to make it from
and beside it what the builder did in that time (build, carrying what). "served" seconds = builder alive and a cell,
Titanium or ore at hand: the seconds the brief's goal counts (no fighter over 30 s without a cell while its base stands
and has Titanium).
Prints: per kind the episodes, games, seconds, the longest, how many over --min; the nocell seconds by base state; the
worst episodes (--list: all over --min).
"""
import re, sys, os, collections, math

ARMED = {120: 'wheeled', 121: 'tracked', 122: 'flyer', 123: 'legged', 201: 'phazer'}
GRAB = (110, 111, 112, 113)
ONAME = {0: '-', 31: 'ore', 33: 'Titanium', 34: 'cell'}
RX = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) a=-?\d+ '
                r'mot=(-?[\d.]+),(-?[\d.]+) v=(-?[\d.]+) task=(\S+) ph=\d+ try=\d+ pp=\d+/\d+ coll=\d load=(\d+)'
                r'(?: g=(-?[\d.]+) my=(-?[\d.]+))?(?: e=(-?[\d.]+))?')
RO = re.compile(r'ACOB t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) held=(\d+) slot=(-?\d+)')
RT = re.compile(r'CBTEAM team=(\d+) side=(\w+) strategy=(\w+)')
STATES = ['builder gone', 'no factory or plant', 'cell ready', 'cell being made', 'Titanium there, plant empty', 'ore only',
          'nothing to make it from']

def scan(path):
    units = collections.defaultdict(list); builders = {}; btr = collections.defaultdict(dict); obs = collections.defaultdict(list)
    strat = {}; end = None; has_e = False; born = set()
    for line in open(path, errors='replace'):
        if 'ACTR' in line:
            if end is not None: continue
            m = RX.search(line)
            if not m: continue
            t = float(m.group(1)); i = int(m.group(2)); ty = int(m.group(3)); team = int(m.group(4))
            if ty in ARMED:
                e = float(m.group(15)) if m.group(15) is not None else None
                if i not in born and m.group(11) == "-" and abs(float(m.group(8))) + abs(float(m.group(9))) == 0: continue   # still in the factory (its program has not started)
                born.add(i)
                if e is not None: has_e = True
                g = float(m.group(13)) if m.group(13) is not None else None
                units[i].append((t, float(m.group(5)), float(m.group(6)), float(m.group(7)), abs(float(m.group(8))) + abs(float(m.group(9))),
                                 float(m.group(10)), m.group(11), e, g, ty, team))
            elif ty in GRAB:
                if team not in builders: builders[team] = (i, float(m.group(5)), float(m.group(6)))
                if builders[team][0] == i: btr[team][int(t)] = (m.group(11), int(m.group(12)))
        elif 'ACOB' in line:
            if end is not None: continue
            m = RO.search(line)
            if m: obs[int(float(m.group(1)))].append((int(m.group(3)), int(m.group(4)), float(m.group(5)), float(m.group(6)), int(m.group(7)), int(m.group(8))))
        elif 'CBTEAM' in line:
            m = RT.search(line)
            if m: strat[int(m.group(1))] = m.group(3)
        elif 'CBRESULT' in line and end is None:
            m = re.search(r't=([\d.]+)', line); end = float(m.group(1)) if m else 0
    return units, builders, btr, obs, strat, has_e

def base_state(team, sec, builders, btr, obs):
    """the base's state in game second sec, and what the builder does"""
    if team not in builders: return 'builder gone', '-'
    b = btr[team].get(sec) or btr[team].get(sec - 1) or btr[team].get(sec + 1)
    if b is None: return 'builder gone', '-'
    hx, hy = builders[team][1], builders[team][2]
    ol = obs.get(sec) or obs.get(sec - 1) or obs.get(sec + 1) or []
    fac = plant = False; pslot = -1; cell = ti = ore = False
    for ty, tm, x, y, held, slot in ol:
        if tm == team and ty == 5: fac = True
        if tm == team and ty == 13: plant = True; pslot = slot
        if ty in (31, 33, 34) and math.hypot(x - hx, y - hy) <= 45:
            if held != 0: continue                # in a unit, a building or a claw: the plant's slot and the builder's load say the rest
            if ty == 34: cell = True
            if ty == 33: ti = True
            if ty == 31: ore = True
    doing = 'build' if b[0] == 'build' else ('carrying ' + ONAME.get(b[1], '?') if b[1] else 'empty claw')
    if not fac and not plant and not cell: return 'no factory or plant', doing
    if cell or pslot == 34 or b[1] == 34: return 'cell ready', doing
    if pslot == 33: return 'cell being made', doing
    if not plant and not cell: return 'no factory or plant', doing
    if ti or b[1] == 33: return 'Titanium there, plant empty', doing
    if ore or b[1] == 31: return 'ore only', doing
    return 'nothing to make it from', doing

def episodes(path, minstand):
    units, builders, btr, obs, strat, has_e = scan(path)
    game = os.path.basename(path).replace('.log', '')
    out = []
    if not has_e: return out, False
    for i, ss in units.items():
        ty, team = ss[0][9], ss[0][10]
        who = f"{strat.get(team, '?')} {ARMED[ty]}"
        # ---- nocell
        a = None; had = False
        for k in range(len(ss) + 1):
            no = k < len(ss) and ss[k][7] is not None and ss[k][7] < 0
            if no and a is None: a = k
            if not no and a is not None:
                t0, t1 = ss[a][0], ss[k - 1][0]
                st = collections.Counter(); do = collections.Counter()
                for sec in range(int(t0), int(t1) + 1):
                    s, d = base_state(team, sec, builders, btr, obs); st[s] += 1; do[d] += 1
                out.append(dict(kind='nocell', sub='robbed' if had else 'new', game=game, who=who, id=i, t=t0, d=t1 - t0, st=dict(st), do=dict(do),
                                open=k == len(ss)))
                a = None
            if k < len(ss) and ss[k][7] is not None and ss[k][7] >= 0: had = True
        # ---- empty
        a = None
        for k in range(len(ss) + 1):
            em = k < len(ss) and ss[k][7] is not None and 0 <= ss[k][7] < 0.05 and abs(ss[k][5]) < 0.2
            if em and a is None: a = k
            if not em and a is not None:
                if ss[k - 1][0] - ss[a][0] >= 5:
                    air = ss[a][8] is not None and ss[a][3] - ss[a][8] > 1.5
                    out.append(dict(kind='empty', sub='in the air' if air else 'on the ground', game=game, who=who, id=i, t=ss[a][0], d=ss[k - 1][0] - ss[a][0]))
                a = None
        # ---- nojob
        a = None
        for k in range(len(ss) + 1):
            ok = False
            if k < len(ss):
                s = ss[k]
                ok = s[7] is not None and s[7] >= 0.05 and s[4] < 0.05 and abs(s[5]) < 0.2 and s[6] in ('wait', '-') and (s[8] is None or s[3] - s[8] < 1.5)
                if ok and a is not None and math.hypot(s[1] - ss[a][1], s[2] - ss[a][2]) > 1: ok = False
            if ok and a is None: a = k
            if not ok and a is not None:
                if ss[k - 1][0] - ss[a][0] > minstand:
                    gain = ss[k - 1][7] - ss[a][7]
                    out.append(dict(kind='nojob', sub='charging' if gain >= 0.05 else 'waiting', game=game, who=who, id=i, t=ss[a][0], d=ss[k - 1][0] - ss[a][0],
                                    e0=ss[a][7], e1=ss[k - 1][7]))
                a = None
    return out, True

def main():
    a = sys.argv[1:]
    def opt(k, d=None): return a[a.index(k) + 1] if k in a else d
    mn = float(opt('--min', '30'))
    paths = []
    skip = set()
    for i, x in enumerate(a):
        if x in ('--min', '--by'): skip.add(i + 1)
    for i, x in enumerate(a):
        if x.startswith('--') or i in skip: continue
        if os.path.isdir(x): paths += sorted(os.path.join(x, f) for f in os.listdir(x) if f.endswith('.log'))
        else: paths.append(x)
    eps = []; n = 0
    for p in paths:
        e, ok = episodes(p, mn)
        if ok: n += 1; eps += e
    print(f"{n} games with the cell in their trace ({len(paths)} logs)")
    served = lambda e: sum(v for k, v in e['st'].items() if k in ('cell ready', 'cell being made', 'Titanium there, plant empty', 'ore only'))
    print("\n| Kind | Episodes | Games | Seconds | Longest | Over %g s |\n|---|---|---|---|---|---|" % mn)
    groups = collections.defaultdict(list)
    for e in eps: groups[(e['kind'], e['sub'])].append(e)
    for k in sorted(groups):
        l = groups[k]
        print(f"| {k[0]}, {k[1]} | {len(l)} | {len(set(e['game'] for e in l))} | {sum(e['d'] for e in l):.0f} | {max(e['d'] for e in l):.0f} | {sum(e['d'] > mn for e in l)} |")
    nc = [e for e in eps if e['kind'] == 'nocell']
    if nc:
        sv = [(served(e), e) for e in nc]
        print(f"\nNo cell while the builder lives and a cell, Titanium or ore is at hand (\"served\" seconds): {sum(s for s, e in sv)} s in {len(nc)} episodes; "
              f"over {mn:g} s: {sum(s > mn for s, e in sv)} episodes in {len(set(e['game'] for s, e in sv if s > mn))} games; longest {max(s for s, e in sv)} s; "
              f"median {sorted(s for s, e in sv)[len(sv) // 2]} s")
        st = collections.Counter(); do = collections.Counter()
        for e in nc:
            st.update(e['st'])
            if served(e) > mn: do.update(e['do'])
        tot = sum(st.values()) or 1
        print("\n| Base state during the seconds without a cell | Seconds | Share |\n|---|---|---|")
        for s in STATES: print(f"| {s} | {st[s]} | {100 * st[s] / tot:.0f} % |")
        if do:
            td = sum(do.values())
            print("\nThe builder in the episodes over %g served s: " % mn + ', '.join(f"{k} {100 * v / td:.0f} %" for k, v in do.most_common()))
        if opt('--by') == 'team':
            bt = collections.defaultdict(list)
            for s, e in sv: bt[e['who']].append(s)
            print("\n| Whose | Episodes | Mean served s | Longest | Over %g s |\n|---|---|---|---|---|" % mn)
            for k in sorted(bt): print(f"| {k} | {len(bt[k])} | {sum(bt[k]) / len(bt[k]):.0f} | {max(bt[k])} | {sum(x > mn for x in bt[k])} |")
        lim = None if '--list' in a else 12
        print("\nWorst (served s | all s | game | whose | from t | base states | builder):")
        for s, e in sorted(sv, key=lambda x: -x[0])[:lim]:
            if s <= mn and '--list' in a: break
            print(f"  {s:4d} | {e['d']:5.0f} | {e['game']} | {e['who']} #{e['id']} {e['sub']} | {e['t']:.0f} | "
                  + ', '.join(f"{k} {v}" for k, v in sorted(e['st'].items(), key=lambda x: -x[1])) + ' | '
                  + ', '.join(f"{k} {v}" for k, v in sorted(e['do'].items(), key=lambda x: -x[1])))
    for kind in ('empty', 'nojob'):
        l = sorted([e for e in eps if e['kind'] == kind], key=lambda e: -e['d'])
        if not l: continue
        print(f"\nLongest {kind}:")
        for e in l[:None if '--list' in a else 8]:
            print(f"  {e['d']:5.0f} s | {e['game']} | {e['who']} #{e['id']} {e['sub']} | from t {e['t']:.0f}" + (f" | cell {e['e0'] * 100:.0f} -> {e['e1'] * 100:.0f} %" if 'e0' in e else ''))

if __name__ == '__main__':
    main()
