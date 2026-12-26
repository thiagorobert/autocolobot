#!/usr/bin/env python3
"""faults.py <log or dir> ...: three faults a viewer sees, counted in traced duel logs (COLOBOT_UNITTRACE=1). Round 50.

  flyers   own flyers that fly into each other: a WingedShooter that touches a WingedShooter of its own team in the air
           (ACHIT) and is lost within 3 s. Counted: flyers lost, and games.
  door     a builder that pushes one of its team's own armed units within 12 m of its own BotFactory: runs of ACHIT lines
           (builder against shooter, same team) with gaps under 1 s that last 2 s or longer. Counted: episodes, seconds.
  ghost    a builder that pushes an unfinished building of its own team (one the engine still holds locked: its
           builder was lost while it built; no radar() returns it): ACHIT builder against a building of its team that
           comes back to again and again: five or more separate bumps against the same building within 20 s or more.
           Counted: episodes, seconds, games.
Prints one line per kind and, with -v, every episode (file, game-s, place)."""
import os, re, sys, collections
SHOOT = {'120', '121', '122', '123', '201'}
BUILD = {'5', '6', '7', '8', '9', '13', '14'}
def scan(log):
    hits = collections.defaultdict(list); fac = {}; lost = {}; flyhit = {}
    for l in open(log, errors='replace'):
        if 'ACHIT ' in l:
            m = re.search(r'ACHIT t=([\d.]+) id=(\d+) type=(\d+) team=(\d) x=(-?[\d.]+) y=(-?[\d.]+) v=\S+ other=(\d+) otype=(\d+) oteam=(\d)', l)
            if not m: continue
            t, i, ty, tm, x, y, o, oty, otm = m.groups(); t = float(t)
            if tm != otm or tm not in '12': continue
            if ty == '110' and (oty in SHOOT or oty in BUILD): hits[(i, o, oty)].append((t, float(x), float(y)))
            elif ty == '122' and oty == '122': flyhit.setdefault(i, (t, float(x), float(y))); flyhit.setdefault(o, (t, float(x), float(y)))
        elif 'ACOB ' in l and ' type=5 ' in l:
            m = re.search(r'type=5 team=(\d) x=(-?[\d.]+) y=(-?[\d.]+)', l)
            if m: fac[m.group(1)] = (float(m.group(2)), float(m.group(3)))
        elif 'CBLOST' in l:
            m = re.search(r'CBLOST t=([\d.]+) team=(\d) id=(\d+) cat=(\w+)', l)
            if m: lost[m.group(3)] = (float(m.group(1)), m.group(4))
    out = dict(flyers=[], door=[], ghost=[])
    for i, (t, x, y) in flyhit.items():
        if i in lost and lost[i][1] == 'WingedShooter' and -1 <= lost[i][0] - (t - 2) <= 4: out['flyers'].append((t, x, y, 0))   # CBLOST's t runs ~2 s behind the trace's
    for (i, o, oty), h in hits.items():
        gap = 1.0 if oty in SHOOT else 15.0
        runs = []; s = e = h[0][0]; p = h[0]; n = 1
        for q in h[1:]:
            if q[0] - e > gap: runs.append((s, e, p, n)); s = q[0]; p = q; n = 0
            if q[0] - e > 1.0: n += 1
            e = q[0]
        runs.append((s, e, p, n))
        for s, e, p, n in runs:
            if oty in SHOOT:
                if e - s >= 2.0: out['door'].append((s, p[1], p[2], e - s))
            elif e - s >= 20.0 and n >= 5: out['ghost'].append((s, p[1], p[2], e - s))
    return out
def main():
    a = [x for x in sys.argv[1:] if x != '-v']; v = '-v' in sys.argv
    files = []
    for p in a:
        if os.path.isdir(p):
            for d, _, fs in os.walk(p): files += [os.path.join(d, f) for f in sorted(fs) if f.endswith('.log')]
        else: files.append(p)
    tot = {k: [0, 0.0, 0] for k in ('flyers', 'door', 'ghost')}; eps = []
    for f in sorted(files):
        r = scan(f)
        for k in tot:
            if r[k]: tot[k][0] += len(r[k]); tot[k][1] += sum(e[3] for e in r[k]); tot[k][2] += 1
            eps += [(k, os.path.basename(f), e) for e in r[k]]
    n = len(files)
    print(f"{n} games | own flyers lost flying into each other: {tot['flyers'][0]} in {tot['flyers'][2]} games | builder pushes its own unit: {tot['door'][0]} times, {tot['door'][1]:.0f} s, in {tot['door'][2]} games | builder bumps the same building of its own again and again: {tot['ghost'][0]} times, {tot['ghost'][1]:.0f} s, in {tot['ghost'][2]} games")
    if v:
        for k, f, e in eps: print(f"  {k} {f} t={e[0]:.0f} at {e[1]:.0f},{e[2]:.0f}" + (f" for {e[3]:.0f} s" if e[3] else ''))
if __name__ == '__main__':
    main()
