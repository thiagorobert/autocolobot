#!/usr/bin/env python3
"""What the builders (grabbers) do with their time, from a game log made with COLOBOT_UNITTRACE=1.

  pauses.py <game.log> [--min 0.6] [--list] [--until <game-s>] [--id <object id>]

The engine's ACTR lines (level/robotmain.cpp AcUnitTrace; one per bot every ~0.1 game-s) give the position, the real
speed and the task in the foreground. This groups each grabber's samples into runs of one activity and sums them:
  steer       the program's own driving (motor() between short waits: ai/shared/cb_drive.txt)
  drive       goto, advancing
  turn        goto, turning on the spot (before leaving, or at the end)
  bump        goto after a collision (the engine's 1-s wait, then a turn and a short advance to one side: phases 5-10)
  path        goto, searching a path (phases 11-13) or following it (15)
  manip       grab() / drop(): the arm's animation
  build       build(): backing off and waiting for the building
  move/turnT  move() / turn()
  wait        wait() in the program (the program's own choice; --list shows where and what the team logged last)
  idle        no task in the foreground
A standstill = a run of samples that stays within 0.3 m, at least --min game-s long, while not in manip.
Prints per grabber: seconds per activity, the collisions (where), the path length, and with --list every standstill.
"""
import re, sys, math, collections

def parse(path, until=None):
    tr = collections.defaultdict(list)   # id -> samples
    msgs = []                            # (t, text)
    rx = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=(-?[\d.]+) a=(-?\d+) '
                    r'mot=(-?[\d.]+),(-?[\d.]+) v=(-?[\d.]+) task=(\S+) ph=(\d+) try=(\d+) pp=(\d+)/(\d+) coll=(\d) load=(\d+)')
    rm = re.compile(r'time: ([\d.]+), msg: (.*)')
    for line in open(path, errors='replace'):
        m = rx.search(line)
        if m:
            t = float(m.group(1))
            if until is not None and t > until: continue
            tr[int(m.group(2))].append(dict(t=t, type=int(m.group(3)), team=int(m.group(4)), x=float(m.group(5)),
                y=float(m.group(6)), a=int(m.group(8)), mot=abs(float(m.group(9))) + abs(float(m.group(10))), v=float(m.group(11)), task=m.group(12), ph=int(m.group(13)),
                tr=int(m.group(14)), coll=int(m.group(17)), load=int(m.group(18))))
            continue
        m = rm.search(line)
        if m: msgs.append((float(m.group(1)), m.group(2).strip()))
    return tr, msgs

def activity(s):
    k = s['task']
    if k == 'goto':
        p = s['ph']
        if p == 1 or p == 4: return 'drive'
        if p == 3: return 'turn'
        if 5 <= p <= 10: return 'bump'
        return 'path'
    if k == 'wait' and s['mot'] > 0.01: return 'steer'
    return {'-': 'idle', 'turn': 'turnT'}.get(k, k)

GRABBERS = (110, 111, 112, 113)   # OBJECT_MOBILEfa/ta/wa/ia

def main():
    a = sys.argv[1:]
    path = a[0]
    mn = float(a[a.index('--min') + 1]) if '--min' in a else 0.6
    until = float(a[a.index('--until') + 1]) if '--until' in a else None
    only = int(a[a.index('--id') + 1]) if '--id' in a else None
    tr, msgs = parse(path, until)
    for oid, ss in sorted(tr.items()):
        if only is not None and oid != only: continue
        if only is None and ss[0]['type'] not in GRABBERS: continue
        team = ss[0]['team']
        dt = 20 * 5 / 1024
        tot = collections.Counter()
        dist = 0.0
        bumps = []
        for i, s in enumerate(ss):
            act = activity(s)
            tot[act] += dt
            if i:
                p = ss[i - 1]
                dist += math.hypot(s['x'] - p['x'], s['y'] - p['y'])
                if act == 'bump' and activity(p) != 'bump': bumps.append(s)
        # standstills
        stills = []
        i = 0
        n = len(ss)
        while i < n:
            j = i
            while j + 1 < n and math.hypot(ss[j + 1]['x'] - ss[i]['x'], ss[j + 1]['y'] - ss[i]['y']) < 0.3: j += 1
            dur = ss[j]['t'] - ss[i]['t']
            if dur >= mn:
                acts = collections.Counter(activity(s) for s in ss[i:j + 1])
                stills.append((ss[i]['t'], dur, ss[i]['x'], ss[i]['y'], acts, ss[i]['load']))
                i = j + 1
            else:
                i += 1
        stand = collections.Counter()
        for t0, dur, x, y, acts, load in stills:
            m = sum(acts.values())
            for k, c in acts.items(): stand[k] += dur * c / m
        life = ss[-1]['t'] - ss[0]['t']
        print(f"== id {oid} team {team} type {ss[0]['type']}: traced {ss[0]['t']:.1f}-{ss[-1]['t']:.1f} s, path {dist:.0f} m, "
              f"{len(bumps)} collisions")
        print("   time by activity (s): " + ", ".join(f"{k} {v:.1f}" for k, v in tot.most_common()))
        st = sum(stand.values())
        print(f"   standing still >= {mn} s: {st:.1f} s of {life:.1f} ({100 * st / max(life, 1e-9):.0f} %): "
              + ", ".join(f"{k} {v:.1f}" for k, v in stand.most_common()))
        if bumps:
            print("   collisions at: " + "; ".join(f"t={b['t']:.1f} ({b['x']:.0f},{b['y']:.0f})" for b in bumps[:30]))
        if '--list' in a:
            mi = 0
            last = {}
            for t0, dur, x, y, acts, load in stills:
                while mi < len(msgs) and msgs[mi][0] <= t0 + dur:
                    tx = msgs[mi][1]
                    mt = re.search(r'team=(\d+)', tx)
                    if mt and tx.startswith(('CBA', 'CBB', 'CBC', 'CBR')) and ' unit ' not in tx and ' guard ' not in tx and ' flyer ' not in tx:
                        last[int(mt.group(1))] = (msgs[mi][0], tx)
                    mi += 1
                lm = last.get(team)
                what = "+".join(f"{k}:{c * dt:.1f}" for k, c in acts.most_common())
                print(f"   still t={t0:6.1f} +{dur:5.1f} at ({x:5.1f},{y:6.1f}) load={load:3d} {what:30s}"
                      + (f" | last: {lm[0]:.1f} {lm[1][:70]}" if lm else ""))

if __name__ == '__main__':
    main()
