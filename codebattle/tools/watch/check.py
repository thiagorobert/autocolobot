#!/usr/bin/env python3
"""Cross-check a reviewer's claims about a clip with the game's own unit trace (COLOBOT_UNITTRACE=1; record.mjs keeps it).

  check.py --trace <clip.trace.log> <answer.txt> [<answer.txt> ...] [--pad 5]

An answer is the reviewer's JSON: {"moments": [{"start_s", "end_s", "robot", "where", "what", "confidence"}]}.
For every moment it prints what the trace says about each robot the words could mean (team from "blue"/"red", kind
from builder / thief / grabber, wheeled, tracked, winged or flyer) between start and end (plus --pad seconds):
how far it drove, how long it pushed (wants to move, does not), stood with the motors off, fired, what it ran into,
tower hits it took, whether it was lost, and what it carried. A first reading is added:
  STUCK    pushed for 3 s or more           IDLE    motors off for 60 % of the time or more
  LOST     destroyed in that time           MOVING  none of these
The reading is not a verdict: whether "stuck" or "lost" was dumb is for a person (or the detector, dumb.py) to say.
"""
import argparse, collections, json, math, re

OTYPE = {4: 'Derrick', 5: 'BotFactory', 6: 'PowerStation', 7: 'Converter', 9: 'DefenseTower', 13: 'PowerPlant', 33: 'Titanium', 34: 'PowerCell',
         110: 'grabber', 120: 'wheeled shooter', 121: 'tracked shooter', 122: 'winged shooter', 123: 'legged shooter'}
RX = re.compile(r'ACTR t=([\d.]+) id=(\d+) type=(\d+) team=(\d+) x=(-?[\d.]+) y=(-?[\d.]+) h=-?[\d.]+ a=-?\d+ mot=(-?[\d.]+),(-?[\d.]+) v=(-?[\d.]+) task=(\S+) .* load=(\d+)')
RH = re.compile(r'ACHIT t=([\d.]+) id=(\d+) .* other=(\d+) otype=(\d+) oteam=(\d+)')
RT = re.compile(r'ACTOWER t=([\d.]+) tower=\d+ team=\d+ hit=(\d+)')
RL = re.compile(r'CBLOST\s+t=([\d.]+) team=\d+ id=(\d+)')

def load(path):
    tr = collections.defaultdict(list); hits = collections.defaultdict(list); tower = collections.defaultdict(list); lost = {}
    for line in open(path, errors='replace'):
        if 'ACTR' in line:
            m = RX.search(line)
            if m and 110 <= int(m.group(3)) <= 123:
                tr[int(m.group(2))].append((float(m.group(1)), float(m.group(5)), float(m.group(6)), max(abs(float(m.group(7))), abs(float(m.group(8)))),
                                            float(m.group(9)), m.group(10), int(m.group(11)), int(m.group(3)), int(m.group(4))))
        elif 'ACHIT' in line:
            m = RH.search(line)
            if m: hits[int(m.group(2))].append((float(m.group(1)), int(m.group(4)), int(m.group(5))))
        elif 'ACTOWER' in line:
            m = RT.search(line)
            if m: tower[int(m.group(2))].append(float(m.group(1)))
        elif 'CBLOST' in line:
            m = RL.search(line)
            if m: lost[int(m.group(2))] = float(m.group(1))
    return tr, hits, tower, lost

def wanted(words):
    w = words.lower()
    team = 1 if 'blue' in w else 2 if 'red' in w else None
    if re.search(r'builder|thief|grabber|claw', w): kinds = {110, 111, 112, 113}
    elif re.search(r'wing|fly|flier|flyer|air', w): kinds = {122}
    elif 'track' in w: kinds = {121}
    elif 'wheel' in w: kinds = {120}
    elif re.search(r'shooter|cannon|gun', w): kinds = {120, 121, 122, 123}
    else: kinds = None
    return team, kinds

def facts(i, ss, t0, t1, hits, tower, lost):
    w = [s for s in ss if t0 <= s[0] <= t1]
    if not w: return None
    path = sum(math.hypot(b[1] - a[1], b[2] - a[2]) for a, b in zip(w, w[1:]))
    dt = [b[0] - a[0] for a, b in zip(w, w[1:])]
    push = sum(d for s, d in zip(w, dt) if s[3] > 0.3 and abs(s[4]) < 0.3)
    off = sum(d for s, d in zip(w, dt) if s[3] < 0.05 and abs(s[4]) < 0.1)
    span = max(w[-1][0] - w[0][0], 0.1)
    ran = collections.Counter(('own ' if ot == w[0][8] else 'enemy ' if ot else '') + OTYPE.get(ty, 'type%d' % ty) for t, ty, ot in hits.get(i, ()) if t0 <= t <= t1)
    th = sum(1 for t in tower.get(i, ()) if t0 <= t <= t1)
    dead = lost.get(i) if i in lost and t0 <= lost[i] <= t1 + 5 else None
    loads = sorted({s[6] for s in w})
    fired = sum(d for s, d in zip(w, dt) if s[5] == 'fire')
    reading = 'LOST' if dead is not None else 'STUCK' if push >= 3 and w[0][7] != 122 else 'IDLE' if off >= 0.6 * span else 'MOVING'
    return {'id': i, 'kind': OTYPE.get(w[0][7], str(w[0][7])), 'team': 'Blue' if w[0][8] == 1 else 'Red', 'seen_s': [round(w[0][0], 1), round(w[-1][0], 1)],
            'from': [round(w[0][1]), round(w[0][2])], 'to': [round(w[-1][1]), round(w[-1][2])], 'drove_m': round(path, 1),
            'net_m': round(math.hypot(w[-1][1] - w[0][1], w[-1][2] - w[0][2]), 1), 'pushed_s': round(push, 1), 'motors_off_s': round(off, 1), 'fired_s': round(fired, 1),
            'ran_into': dict(ran.most_common(3)), 'tower_hits': th, 'lost_at': dead, 'carried': loads, 'reading': reading}

ap = argparse.ArgumentParser()
ap.add_argument('--trace', required=True); ap.add_argument('answers', nargs='+'); ap.add_argument('--pad', type=float, default=5.0)
ap.add_argument('--json', help='also write everything to this file')
a = ap.parse_args()
tr, hits, tower, lost = load(a.trace)
allout = {}
for path in a.answers:
    text = open(path).read()
    m = re.search(r'\{.*\}', text, re.S)
    try: moments = json.loads(m.group(0)).get('moments', []) if m else []
    except ValueError: moments = []; print('%s: the answer is not JSON' % path)
    print('== %s: %d moments' % (path, len(moments)))
    out = []
    for k, mo in enumerate(moments):
        t0, t1 = float(mo.get('start_s', 0)) - a.pad, float(mo.get('end_s', 0)) + a.pad
        team, kinds = wanted(str(mo.get('robot', '')))
        cands = [f for i, ss in sorted(tr.items()) if (team is None or ss[0][8] == team) and (kinds is None or ss[0][7] in kinds)
                 for f in [facts(i, ss, t0, t1, hits, tower, lost)] if f]
        print(' %d. %s-%s s, %s (sure %s): %s' % (k + 1, mo.get('start_s'), mo.get('end_s'), mo.get('robot'), mo.get('confidence'), str(mo.get('what'))[:150]))
        for f in cands:
            print('      trace: %(reading)s %(team)s %(kind)s id %(id)d, seen %(seen_s)s, %(from)s -> %(to)s, drove %(drove_m)s m (net %(net_m)s), pushed %(pushed_s)s s, '
                  'motors off %(motors_off_s)s s, fired %(fired_s)s s, ran into %(ran_into)s, tower hits %(tower_hits)d, lost at %(lost_at)s, carried %(carried)s' % f)
        if not cands: print('      trace: no such robot in that time')
        out.append({'moment': mo, 'trace': cands})
    allout[path] = out
if a.json: json.dump(allout, open(a.json, 'w'), indent=1)
