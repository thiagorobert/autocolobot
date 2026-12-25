#!/usr/bin/env python3
"""Tower statistics of an evolution run played with the towers rule (round 32, run 3).
  towerstats.py <state dir>
Reads games.jsonl (twhit: tower hits taken by a team; kills: [t, victim type, victim team, killer type, killer team, m up])
and tree.jsonl (the genes).  A "tower team" has the gene towers > 0; its towers "fired" in a game when the other team took a hit."""
import json, sys, collections, os
FLY, TOWER = 122, 9
GROUND = (120, 121, 123, 110)      # wheeled, tracked, legged shooters and the builder
def main():
    d = sys.argv[1]
    gs = [json.loads(l) for l in open(os.path.join(d, 'games.jsonl'))]
    gen = {}
    for l in open(os.path.join(d, 'tree.jsonl')):
        t = json.loads(l); gen[t['id']] = t
    def tw(x): return gen[x]['genome'].get('towers', 0) if isinstance(x, int) and x in gen else 0
    def kind(x):
        if not isinstance(x, int): return {'A': 'Blitz', 'B': 'Hawk', 'C': 'Thieves', 'R': 'Rush', 'W': 'Skyrush'}.get(x, str(x))
        return 'evolved'
    n = len(gs); res = collections.Counter(g['reason'] for g in gs)
    print(f'games {n}  script errors {sum(1 for g in gs if g["err"])}  reasons {dict(res)}')
    rows = collections.defaultdict(lambda: [0, 0, 0, 0, 0])    # games, wins, fired, hits, time-limit
    vs = collections.defaultdict(lambda: [0, 0])
    kills = collections.Counter(); tg = 0
    for g in gs:
        sides = {1: g['a'], 2: g['b']}
        for me, x in sides.items():
            k = tw(x); other = 3 - me
            hits = g['twhit'].get(str(other), g['twhit'].get(other, 0)) if k else 0
            key = 'no tower gene' if isinstance(x, int) and not k else (f'{k} tower(s), after {gen[x]["genome"].get("tower_after", 0)} unit(s)' if k else None)
            if key is None: continue
            r = rows[key]; r[0] += 1; r[1] += g['winner'] == me; r[2] += hits > 0; r[3] += hits; r[4] += g['reason'] == 'timeout'
            if k:
                o = sides[other]; v = vs[kind(o)]; v[0] += 1; v[1] += g['winner'] == me
        if sum(g['twhit'].values()): tg += 1
        for t, vt, vteam, kt, kteam, up in g['kills']:
            if kt == TOWER: kills['flyer' if vt == FLY else 'ground robot' if vt in GROUND else f'other {vt}'] += 1
    print(f'games with a tower hit: {tg} of {n}')
    print('| Team has | games | won | towers fired in | hits | at the time limit |\n|---|---|---|---|---|---|')
    for k in sorted(rows):
        r = rows[k]; print(f'| {k} | {r[0]} | {r[1]} ({100 * r[1] // max(1, r[0])} %) | {r[2]} | {r[3]} | {r[4]} |')
    print('tower teams against:', ', '.join(f'{k} {v[1]} of {v[0]}' for k, v in sorted(vs.items())))
    print('robots destroyed by towers:', dict(kills))
    to = [g for g in gs if g['reason'] == 'timeout']
    print(f'time-limit games {len(to)}; with tower hits {sum(1 for g in to if sum(g["twhit"].values()))}')
if __name__ == '__main__':
    main()
