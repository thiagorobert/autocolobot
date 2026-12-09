#!/usr/bin/env python3
"""Generate the v5-duo saves (2 tanks + 1 escort flyer) from variants/v5-dry-ants (2026-12-08).

    python3 make_duo_variants.py            # (re)writes v5-duo's save (CONFIGS)
    python3 make_duo_variants.py NAME...    # only these CONFIGS / PROBES entries (probe dirs are not in git)

v5-duo (parent v5-pace) holds the AI (escort-behind flyer, rank-based tank hunt, queen knobs). Its save and
each probe variant's save (PROBES; parent v5-duo, savegame only) are derived from v5-dry-ants' save (the V5 layout,
with the ship/buildings grounded), keeping:
  - TANKS: the 2 TrackedShooters kept (with their NuclearCells), the WingedShooter 300 and the base;
  - `inner`: how many of the 40 ants around the queens (r 30-150) are kept (evenly over the list by id);
  - `outer`: how many of the 20 dry outer-ring ants (r ~365) are kept (evenly by angle);
  - `qshield`: queen shield (V5: 0.5; 0.001 per particle hit, so 0.2 = 200 hits per queen);
  - `period`, `cap`: queen spawn knobs passed as cmdline(3), cmdline(4) (v5-duo/ai/queen_volcano.txt):
    a queen tries to spawn every `period` + ~1.5 game s while fewer than `cap` ants are alive
    (V5: period 1, cap 80).
"""
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'v5-dry-ants', 'savegame', 'data.sav')
TANKS = [150, 154]          # (600,-630) and (630,-600): line abreast across the axis to the queens
DROP_TANKS = [151, 152, 153, 155]

# name: (parents, inner, outer, qshield, period, cap)
CONFIGS = {
    # 12-08: 36 inner + 8 outer ants, queens 0.4, cap = start + 2 (see PROBES for how it was picked)
    'v5-duo':      (None,       36, 8, 0.40, 6, 46),
}
# Balance probes (parent v5-duo: same AI, only the save differs). Not written by default:
# `python3 make_duo_variants.py v5-duo-p4` recreates one. Results 12-08, headless, N=2 each
# (W/L; tank shield lost of 2.0 per game):
#   14/6 q0.2 cap 27 (the first v5-duo): 2/0; 0.4, 0.2, both with 12-15 game-min stray tails
#     (7 spawned ants walk off: spawned ants have no patrol zone)
#   p1 2/0 1.0, 0.3 | p2 2/0 1.2, 0.9 | p3 2/0 1.1, 1.4 | p6 2/0 1.2, 0.8 | p7 2/0 1.1, 1.0
#   p4 1/1 (early swarm), 0.5 | p5 1/1 (early swarm), 0.3
PROBES = {
    'v5-duo-p1':   (['v5-duo'], 24, 6, 0.30, 6, 32),
    'v5-duo-p2':   (['v5-duo'], 30, 8, 0.30, 6, 40),
    'v5-duo-p3':   (['v5-duo'], 20, 6, 0.40, 6, 30),
    'v5-duo-p4':   (['v5-duo'], 40, 10, 0.40, 6, 50),
    'v5-duo-p5':   (['v5-duo'], 40, 20, 0.50, 6, 60),
    'v5-duo-p6':   (['v5-duo'], 30, 8, 0.40, 6, 40),
    'v5-duo-p7':   (['v5-duo'], 24, 6, 0.50, 6, 32),
}


def oid(line):
    m = re.search(r'\bid=(\d+)\b', line)
    return int(m.group(1)) if m else None


def pos(line):
    m = re.search(r'\bpos=([-\d.]+);([-\d.]+);([-\d.]+)', line)
    return tuple(float(v) for v in m.groups())


def evenly(items, n):
    """n items spread evenly over the list (the first one included)."""
    if n >= len(items):
        return list(items)
    if n <= 0:
        return []
    return [items[int(i * len(items) / n)] for i in range(n)]


def make_save(inner, outer, qshield, period, cap):
    lines = open(SRC, encoding='latin-1').read().split('\n')
    ants_in, ants_out = [], []
    for ln in lines:
        if 'type=AlienAnt' in ln:
            x, _, z = pos(ln)
            (ants_in if math.hypot(x, z) < 200 else ants_out).append(ln)
    ants_in.sort(key=oid)
    ants_out.sort(key=lambda ln: math.atan2(pos(ln)[2], pos(ln)[0]))
    keep_ants = {oid(ln) for ln in evenly(ants_in, inner) + evenly(ants_out, outer)}
    out = []
    i = 0
    while i < len(lines):
        ln = lines[i]
        # a NuclearCell line directly followed by its bot
        if ln.startswith('CreatePower') and i + 1 < len(lines) and oid(lines[i + 1]) in DROP_TANKS:
            i += 2
            continue
        if 'type=AlienAnt' in ln and oid(ln) not in keep_ants:
            i += 1
            continue
        if 'type=AlienQueen' in ln:
            ln = re.sub(r'\bshield=[\d.]+', 'shield=%g' % qshield, ln)
            ln = re.sub(r'\bcmdline=([-\d.]+);([-\d.]+);([-\d.]+)\b[;\d.]*',
                        lambda m: 'cmdline=%s;%s;%s;%g;%g' % (m.group(1), m.group(2), m.group(3), period, cap), ln)
        out.append(ln)
        i += 1
    text = '\n'.join(out)
    assert text.count('type=TrackedShooter') == len(TANKS), text.count('type=TrackedShooter')
    assert text.count('type=WingedShooter') == 1
    assert text.count('type=AlienAnt') == len(keep_ants)
    return text


def main(names):
    todo = {n: PROBES.get(n) or CONFIGS[n] for n in names} if names else CONFIGS
    for name, (parents, inner, outer, qshield, period, cap) in todo.items():
        d = os.path.join(HERE, name)
        os.makedirs(os.path.join(d, 'savegame'), exist_ok=True)
        if parents is not None:
            with open(os.path.join(d, 'parent'), 'w') as f:
                f.write('\n'.join(parents) + '\n')
        with open(os.path.join(d, 'savegame', 'data.sav'), 'w', encoding='latin-1') as f:
            f.write(make_save(inner, outer, qshield, period, cap))
        print('%-14s inner=%d outer=%d qshield=%g period=%g cap=%d' % (name, inner, outer, qshield, period, cap))


if __name__ == '__main__':
    unknown = [n for n in sys.argv[1:] if n not in CONFIGS and n not in PROBES]
    if unknown:
        sys.exit('unknown config(s): %s' % ' '.join(unknown))
    main(sys.argv[1:])
