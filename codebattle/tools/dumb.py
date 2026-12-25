#!/usr/bin/env python3
"""Robots that look dumb, found in game logs made with COLOBOT_UNITTRACE=1 (duel_batch.py --trace).  (12-23, round 26)

  dumb.py <log or dir> [<log or dir> ...] [--list] [--cross] [--top 25] [--jobs 3]

From the engine's ACTR lines (every bot's position, motor wish, real speed and task, every ~0.1 game-s) and ACHIT
lines (what a bot touches), per robot:
  push    it wants to move (motor wish > 0.3) and stays within 0.5 m for more than 3 s (not counted: a robot the
          Thieves have robbed of its cell, whose motor still "wants")
  repeat  the same failed way again: 3 or more pushes of at least 1 s at one spot (1.5 m), less than 30 s apart
          (counted once, with the time from the first push to the last; its pushes are not counted under "push")
  dither  (armed ground units) forward and back: in 20 s it drives 30 m or more with four or more reversals and ends less than 8 m from
          where it began (counted until it leaves that 8 m)
  beside  it stays within 12 m of one enemy robot for more than 20 s, moves less than 8 m and never fires or
          uses its arm in that time (flyers as the one waiting are left out: they hover over a target between bursts)
  trail   the same, but it moves (8 m or more): it follows a target without acting
  hold    (listed apart, as meant since round 28) an armed unit keeps its place on a slope with the motors while it
          fires (the motor wants to move for more than 3 s within 0.5 m, 40 % or more of that time in a burst)
  cross   (listed apart, round 30) a slow or failed river crossing. The far bank is the strip between the water and the
          flat ground on the enemy's side (stock map 19-31 m past the river's middle, long map the ramp at 62-75 m).
          An attempt = an armed ground unit comes up into that strip from the water; it ends on the flat ground
          ("got over"), back below the strip for 5 s ("turned back"), or with the unit or the game ("ended there").
          Listed when it takes more than 12 s, or fails after more than 6 s. Per attempt: seconds it slid backward
          (speed < -0.3 m/s without a reverse order), seconds the motor ran without progress (wish > 0.3, speed
          < 0.5 m/s, not in a burst), seconds firing. All attempts, clean ones too, are summed per chassis.
  stand   it stands with the motors off and no task but wait() for more than 30 s (listed apart: often a rule
          working as meant - a unit waiting for its cell, a guard at its post - so read the cause, not the count)
A cause = kind + whose robot (strategy letter and chassis) + against what (the ACHIT partner seen most in that time)
+ how it drove (goto = the engine's goto(), steer = the program's own motor(), move = move()).
The trace has robots only: a robot idle beside an item it needs (a loose cell) shows up as "beside"/"stand" only
when an enemy robot is near too; the Thieves' own log lines (CBC ... loose) say the rest.
Prints the causes with episodes, games and seconds, most seconds first; --list adds every episode.
"""
import re, sys, os, math, collections
from concurrent.futures import ProcessPoolExecutor

KIND = {110: 'grabber', 111: 'grabber', 112: 'grabber', 113: 'grabber', 120: 'wheeled', 121: 'tracked', 122: 'flyer', 123: 'legged'}
OTYPE = {4: 'Derrick', 5: 'BotFactory', 6: 'PowerStation', 7: 'Converter', 8: 'RepairCenter', 9: 'DefenseTower', 11: 'ResearchCenter',
         13: 'PowerPlant', 31: 'TitaniumOre', 33: 'Titanium', 34: 'PowerCell', 606: 'factory ruin'}
RX = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) a=-?\d+ '
                r'mot=(-?[\d.]+),(-?[\d.]+) v=(-?[\d.]+) task=(\S+) ph=(\d+) try=\d+ pp=\d+/\d+ coll=(\d) load=(\d+)')
RH = re.compile(r'ACHIT t=([\d.]+) id=(\d+) .* other=(\d+) otype=(\d+) oteam=(\d+)')

def okind(ty, oteam, team):
    n = OTYPE.get(ty) or (KIND.get(ty) and 'robot') or f'type{ty}'
    if oteam == 0: return n
    return ('own ' if oteam == team else 'enemy ') + n

def scan(path):
    tr = collections.defaultdict(list); hits = collections.defaultdict(list); side = {}; res = None; robbed = {}
    for line in open(path, errors='replace'):
        if res and ('ACTR' in line or 'ACHIT' in line): continue    # (round 28) the game is over: the trace runs on ~2 s
        if 'ACTR' in line:
            m = RX.search(line)
            if not m: continue
            ty = int(m.group(3))
            if ty not in KIND: continue
            tr[int(m.group(2))].append((float(m.group(1)), float(m.group(5)), float(m.group(6)), float(m.group(8)), float(m.group(9)),
                                        float(m.group(10)), m.group(11), int(m.group(12)), ty, int(m.group(4)), int(m.group(14)), float(m.group(7))))
        elif 'ACHIT' in line:
            m = RH.search(line)
            if m: hits[int(m.group(2))].append((float(m.group(1)), int(m.group(4)), int(m.group(5))))
        elif 'CBTEAM' in line:
            m = re.search(r'team=(\d) side=(\w)', line)
            if m: side[int(m.group(1))] = m.group(2)
        elif 'stole cell from=' in line:                           # a robbed robot cannot move: its motor's wish is no push
            m = re.search(r'time: ([\d.]+), msg: .*stole cell from=(\d+)', line)
            if m: robbed.setdefault(int(m.group(2)), float(m.group(1)) - 1)
        elif 'CBRESULT' in line:
            m = re.search(r'winner=(\d) reason=([\w-]+).* t=([\d.]+)', line)
            if m: res = (int(m.group(1)), m.group(2), float(m.group(3)))
    game = os.path.basename(path)[:-4]
    eps = []                                                       # (game, cause, t0, dur, id, x, y)
    cross = []                                                     # every attempt at the far bank: see crossings()
    homes = [abs(ss[0][2]) for i, ss in tr.items() if ss[0][8] in (110, 111, 112, 113) and ss[0][0] < 1]
    zone = (62.0, 75.0, 17.0) if homes and max(homes) > 60 else (19.0, 31.0, 19.0)   # far bank from, to; the water's edge (long map / stock)
    def who(ss): return f"{side.get(ss[0][9], '?')} {KIND[ss[0][8]]}"
    def against(i, t0, t1, team):
        c = collections.Counter((ty, ot) for t, ty, ot in hits.get(i, ()) if t0 - 0.3 <= t <= t1 + 0.3)
        if not c: return 'nothing it touches'
        (ty, ot), _ = c.most_common(1)[0]
        return okind(ty, ot, team)
    def mode(ss, a, b):
        c = collections.Counter('goto' if s[6] == 'goto' else 'move' if s[6] == 'move' else 'steer' for s in ss[a:b + 1] if abs(s[3]) > 0.3)
        return c.most_common(1)[0][0] if c else '-'
    for i, ss in tr.items():
        team = ss[0][9]; n = len(ss)
        # ---- pushes: runs within 0.5 m of their first sample, by the time the motor wanted to move
        runs = []
        if ss[0][8] != 122:
            a = 0
            while a < n:
                if abs(ss[a][3]) <= 0.3: a += 1; continue
                b = a
                while b + 1 < n and math.hypot(ss[b + 1][1] - ss[a][1], ss[b + 1][2] - ss[a][2]) < 0.5: b += 1
                while b > a and abs(ss[b][3]) <= 0.3: b -= 1
                want = sum(ss[k + 1][0] - ss[k][0] for k in range(a, b) if abs(ss[k][3]) > 0.3)
                fire = sum(ss[k + 1][0] - ss[k][0] for k in range(a, b) if abs(ss[k][3]) > 0.3 and ss[k][6] == 'fire')
                if fire >= 0.4 * want and want >= 1.0:             # (round 28) it holds its place on a slope while it fires
                    if want > 3.0: eps.append((game, f"hold | {who(ss)} | fires |", ss[a][0], want, i, ss[a][1], ss[a][2]))
                elif want >= 1.0 and not (i in robbed and ss[a][0] >= robbed[i]): runs.append((a, b, want))
                a = b + 1
        used = set()
        k = 0
        while k < len(runs):
            grp = [k]
            for j in range(k + 1, len(runs)):
                p, q = ss[runs[grp[-1]][0]], ss[runs[j][0]]
                if q[0] - ss[runs[grp[-1]][1]][0] < 30 and math.hypot(q[1] - ss[runs[k][0]][1], q[2] - ss[runs[k][0]][2]) < 1.5: grp.append(j)
                elif q[0] - ss[runs[grp[-1]][1]][0] >= 30: break
            if len(grp) >= 3:
                a, b = runs[grp[0]][0], runs[grp[-1]][1]
                eps.append((game, f"repeat | {who(ss)} | {against(i, ss[a][0], ss[b][0], team)} | {mode(ss, a, b)}", ss[a][0], ss[b][0] - ss[a][0], i, ss[a][1], ss[a][2]))
                used.update(grp); k = grp[-1] + 1
            else: k += 1
        for j, (a, b, want) in enumerate(runs):
            if j in used or want <= 3.0: continue
            eps.append((game, f"push | {who(ss)} | {against(i, ss[a][0], ss[b][0], team)} | {mode(ss, a, b)}", ss[a][0], want, i, ss[a][1], ss[a][2]))
        # ---- dither: forward and back without getting anywhere (seen by r27's video review: 90 m driven for 5 m)
        if ss[0][8] in (120, 121, 123):                            # armed ground units (a builder shuttles between its jobs)
            a = 0
            while a < n:
                b = a; path = 0.0; rev = 0; sg = 0
                while b + 1 < n and ss[b + 1][0] - ss[a][0] <= 20:
                    path += math.hypot(ss[b + 1][1] - ss[b][1], ss[b + 1][2] - ss[b][2]); b += 1
                    g = 1 if ss[b][3] > 0.3 else -1 if ss[b][3] < -0.3 else 0
                    if g and sg and g != sg: rev += 1
                    if g: sg = g
                if ss[b][0] - ss[a][0] > 18 and path >= 30 and rev >= 4 and math.hypot(ss[b][1] - ss[a][1], ss[b][2] - ss[a][2]) < 8 \
                        and not (i in robbed and ss[a][0] >= robbed[i]):
                    e = b                                          # extend while it goes on: still there, still driving
                    while e + 50 < n and math.hypot(ss[e + 50][1] - ss[a][1], ss[e + 50][2] - ss[a][2]) < 8 \
                            and sum(math.hypot(ss[k + 1][1] - ss[k][1], ss[k + 1][2] - ss[k][2]) for k in range(e, e + 50)) >= 7: e += 50
                    eps.append((game, f"dither | {who(ss)} | {'fires meanwhile' if any(x[6] == 'fire' for x in ss[a:e + 1]) else 'never fires'} |", ss[a][0], ss[e][0] - ss[a][0], i, ss[a][1], ss[a][2]))
                    a = e + 1
                else: a += 10
        if ss[0][8] in (120, 121, 123): crossings(game, i, ss, zone, who(ss), res, eps, cross)
        # ---- stand: motors off, no task but wait, more than 30 s
        a = 0
        while a < n:
            if abs(ss[a][3]) > 0.05 or abs(ss[a][4]) > 0.05 or abs(ss[a][5]) > 0.2 or ss[a][6] not in ('wait', '-'): a += 1; continue
            b = a
            while b + 1 < n and abs(ss[b + 1][3]) <= 0.05 and abs(ss[b + 1][4]) <= 0.05 and abs(ss[b + 1][5]) <= 0.2 and ss[b + 1][6] in ('wait', '-') \
                    and ss[b + 1][0] - ss[b][0] < 1: b += 1
            if ss[b][0] - ss[a][0] > 30:
                eps.append((game, f"stand | {who(ss)} | {'carrying ' + OTYPE.get(ss[a][10], '?') if ss[a][10] else 'empty'} |", ss[a][0], ss[b][0] - ss[a][0], i, ss[a][1], ss[a][2]))
            a = b + 1
    # ---- beside / trail: within 12 m of one enemy robot for more than 20 s without firing or using the arm
    pos = {i: {s[0]: (s[1], s[2]) for s in ss} for i, ss in tr.items()}
    for i, ss in tr.items():
        if ss[0][8] == 122: continue
        for j, so in tr.items():
            if so[0][9] == ss[0][9]: continue
            pj = pos[j]; a = None
            def close(a, b):
                if a is None or ss[b][0] - ss[a][0] <= 20: return
                if any(s[6] in ('fire', 'manip') for s in ss[a:b + 1]): return
                path = sum(math.hypot(ss[k + 1][1] - ss[k][1], ss[k + 1][2] - ss[k][2]) for k in range(a, b))
                eps.append((game, f"{'trail' if path >= 8 else 'beside'} | {who(ss)} | enemy {KIND[so[0][8]]} |", ss[a][0], ss[b][0] - ss[a][0], i, ss[a][1], ss[a][2]))
            last = None
            for k, s in enumerate(ss):
                q = pj.get(s[0])
                near = q is not None and math.hypot(s[1] - q[0], s[2] - q[1]) < 12
                if near and (s[6] in ('fire', 'manip')): close(a, last); a = None; near = False
                if near:
                    if a is None: a = k
                    last = k
                elif a is not None: close(a, last); a = None
            close(a, last)
    scan.teams = {i: ss[0][9] for i, ss in tr.items()}        # (round 32) robot id -> team of the last log scanned, for per_team()
    return game, res, eps, cross

def per_team(path):
    """(round 32, for tools/evo/evo.py) what one game cost each team: {team: [stuck and aimless s, slow or failed crossing s,
    attempts at the far bank, attempts that got over]}. The kinds are main()'s first and third groups."""
    game, res, eps, cross = scan(path)
    tm = scan.teams; out = {1: [0.0, 0.0, 0, 0], 2: [0.0, 0.0, 0, 0]}
    for e in eps:
        k = e[1].split(' | ')[0]; t = tm.get(e[4])
        if t not in out: continue
        if k in ('push', 'repeat', 'dither', 'beside', 'trail'): out[t][0] += e[3]
        elif k == 'cross': out[t][1] += e[3]
    for c in cross:
        t = tm.get(c[1])
        if t in out: out[t][2] += 1; out[t][3] += c[6] == 'got over'
    return {t: [round(v[0], 1), round(v[1], 1), v[2], v[3]] for t, v in out.items()}

def crossings(game, i, ss, zone, who, res, eps, cross):
    """(round 30) the unit's attempts at the far bank; appends to cross (game, id, chassis, who, t0, dur, outcome, slide, noprog,
    fire, twater) and, for a slow or failed one, a 'cross' episode."""
    bot, top, wat = zone
    sg = 1 if ss[0][2] < 0 else -1                                 # its home is where it first stood: e = metres past the river's middle
    n = len(ss); k = 1; tw = None
    while k < n:
        e0, e1 = ss[k - 1][2] * sg, ss[k][2] * sg
        if e0 < -wat <= e1: tw = ss[k][0]                          # into the water from its own side
        if not (e0 < bot <= e1 < top): k += 1; continue
        a = k; out = None; below = None; b = k
        while b + 1 < n:
            b += 1; e = ss[b][2] * sg
            if e >= top: out = 'got over'; break
            if e < bot - 3:
                if below is None: below = b
                elif ss[b][0] - ss[below][0] > 5: out = 'turned back'; b = below; break
            elif e >= bot: below = None
        if out is None:
            out = 'ended there'
            if below is not None: b = below
        slide = noprog = fire = 0.0
        for j in range(a, b):
            dt = ss[j + 1][0] - ss[j][0]
            if dt > 1: continue
            if ss[j][5] < -0.3 and ss[j][3] > -0.1: slide += dt
            if ss[j][6] == 'fire': fire += dt
            elif ss[j][3] > 0.3 and abs(ss[j][5]) < 0.5: noprog += dt
        dur = ss[b][0] - ss[a][0]
        cross.append((game, i, KIND[ss[0][8]], who, ss[a][0], dur, out, slide, noprog, fire, ss[a][0] - tw if tw is not None else None))
        if dur > 12 or (out != 'got over' and dur > 6):
            eps.append((game, f"cross | {who} | {'slow, ' if out == 'got over' else ''}{out} |", ss[a][0], dur, i, ss[a][1], ss[a][2]))
        k = b + 1

def main():
    a = sys.argv[1:]
    def opt(k, d=None): return a[a.index(k) + 1] if k in a else d
    paths = []
    skip = False
    for x in a:
        if skip: skip = False; continue
        if x in ('--top', '--jobs'): skip = True; continue
        if x.startswith('--'): continue
        if os.path.isdir(x): paths += [os.path.join(d, f) for d, _, fs in os.walk(x) for f in sorted(fs) if f.endswith('.log') and '/run/' not in d]
        else: paths.append(x)
    paths.sort()
    with ProcessPoolExecutor(int(opt('--jobs', '3'))) as ex: out = list(ex.map(scan, paths))
    eps = [e for _, _, es, _ in out for e in es]
    cr = [c for _, _, _, cs in out for c in cs]
    print(f"{len(out)} games, {sum(1 for _, r, _, _ in out if r)} with a result; game time {sum(r[2] for _, r, _, _ in out if r):.0f} s")
    for title, kinds in (("stuck and aimless (push, repeat, dither, beside, trail)", ('push', 'repeat', 'dither', 'beside', 'trail')), ("standing more than 30 s, holding on a slope while firing (read the cause)", ('stand', 'hold')),
                         ("slow or failed river crossings (more than 12 s on the far bank, or turned back / ended there after more than 6 s)", ('cross',))):
        sel = [e for e in eps if e[1].split(' | ')[0] in kinds]
        print(f"\n== {title}: {len(sel)} episodes in {len(set(e[0] for e in sel))} games, {sum(e[3] for e in sel):.0f} s")
        by = collections.defaultdict(list)
        for e in sel: by[e[1]].append(e)
        print("   episodes  games  seconds  longest  cause (kind | whose | against what | how)")
        for c, es in sorted(by.items(), key=lambda kv: -sum(e[3] for e in kv[1]))[:int(opt('--top', '25'))]:
            print(f"   {len(es):8d}  {len(set(e[0] for e in es)):5d}  {sum(e[3] for e in es):7.0f}  {max(e[3] for e in es):7.0f}  {c}")
        tot = collections.Counter()
        for e in sel: tot[e[1].split(' | ')[0]] += 1
        print("   by kind: " + ", ".join(f"{k} {v}" for k, v in tot.most_common()))
    print("\n== the far bank, every attempt (clean ones too), by chassis")
    print("   chassis   attempts  got over  turned back  ended there  median s (got over)  from the water, median s  s on the bank  slid back s  motor without progress s  firing s")
    def med(l): l = sorted(l); return float('nan') if not l else l[len(l) // 2] if len(l) % 2 else (l[len(l) // 2 - 1] + l[len(l) // 2]) / 2
    for ch in ('wheeled', 'tracked', 'legged'):
        cs = [c for c in cr if c[2] == ch]
        if not cs: continue
        ov = [c for c in cs if c[6] == 'got over']
        print(f"   {ch:8s}  {len(cs):8d}  {len(ov):8d}  {sum(c[6] == 'turned back' for c in cs):11d}  {sum(c[6] == 'ended there' for c in cs):11d}  {med([c[5] for c in ov]):19.1f}  "
              f"{med([c[10] + c[5] for c in ov if c[10] is not None]):24.1f}  {sum(c[5] for c in cs):13.0f}  {sum(c[7] for c in cs):11.0f}  {sum(c[8] for c in cs):24.0f}  {sum(c[9] for c in cs):8.0f}")
    if '--cross' in a:
        print()
        for c in sorted(cr): print(f"{c[0]} id={c[1]} {c[3]} t={c[4]:.1f} +{c[5]:.1f} {c[6]}: slid {c[7]:.1f} s, motor without progress {c[8]:.1f} s, firing {c[9]:.1f} s" + (f", {c[10]:.1f} s after entering the water" if c[10] is not None else ''))
    if '--list' in a:
        print()
        for e in sorted(eps, key=lambda e: (e[0], e[2])):
            print(f"{e[0]} t={e[2]:.1f} +{e[3]:.1f} id={e[4]} at ({e[5]:.0f},{e[6]:.0f}) {e[1]}")

if __name__ == '__main__':
    main()
