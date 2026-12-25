#!/usr/bin/env python3
"""(round 40) How strong are Phazer teams under a rule set? Each team in a JSON list plays the five hand-written teams
on both sides, on the short and the long map (quick start), one seed: 20 games a team.

  phzeval.py --state DIR --teams teams.json --rules flycost,outboth,towers,latephazer [--fly 1,2] [--phz 1] [--jobs 4] [--seed 1001]

Prints per team: wins of 20, wins per opponent, the shortest win, and the time of its first Phazer. DIR/eval.jsonl keeps the games.
"""
import json, os, sys, time
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import evo

def main():
    a = sys.argv[1:]
    def opt(k, d=None): return a[a.index(k) + 1] if k in a else d
    state = os.path.abspath(opt('--state')); os.makedirs(state, exist_ok=True)
    evo.set_rules(opt('--rules').split(','), opt('--fly').split(',') if opt('--fly') else None, opt('--phz'))
    if os.nice(0) < 19: os.nice(19 - os.nice(0))
    teams = json.load(open(opt('--teams'))); seed = int(opt('--seed', '1001'))
    for st in ('quick', 'long-quick'): evo.template(state, st)
    jobs = [(t, h, st, side) for t in teams for h in evo.HAND for st in ('quick', 'long-quick') for side in (1, 2)]
    stopf = os.environ.get('STOPF', '/nonexistent')
    def one(j):
        t, h, st, side = j
        if os.path.exists(stopf): return None
        while os.getloadavg()[0] > float(os.environ.get('EVO_MAXLOAD', '13')): time.sleep(20)
        r = evo.play(state, t, h, st, seed) if side == 1 else evo.play(state, h, t, st, seed)
        r.update(team=t['name'], opp=h, start=st, side=side)
        return r
    out = []
    with ThreadPoolExecutor(int(opt('--jobs', '4'))) as ex:
        for r in ex.map(one, jobs):
            if r is None: continue
            out.append(r)
            with open(os.path.join(state, 'eval.jsonl'), 'a') as f: f.write(json.dumps(r) + '\n')
    print(f"rules {evo.rtag()}, seed {seed}")
    tw = tg = 0
    for t in teams:
        g = [r for r in out if r['team'] == t['name']]
        won = [r for r in g if r['winner'] == r['side']]
        per = {h: sum(1 for r in won if r['opp'] == h) for h in evo.HAND}
        ph = [b[1] for r in g for b in r['built'].get(str(r['side']), r['built'].get(r['side'], [])) if b[0] == 'PhazerShooter']
        first = [min([b[1] for b in r['built'].get(str(r['side']), r['built'].get(r['side'], [])) if b[0] == 'PhazerShooter'] or [9999]) for r in g]
        first = sorted(x for x in first if x < 9999)
        tw += len(won); tg += len(g)
        print(f"{t['name']:10s} {len(won):2d} of {len(g)}  " + ' '.join(f"{evo.HAND[h]} {per[h]}/4" for h in evo.HAND)
              + f"  shortest win {min([r['t'] for r in won] or [0]):.0f} s  wins under 120 s: {sum(1 for r in won if r['t'] < 120)}"
              + f"  first Phazer ordered: median {first[len(first) // 2] if first else '-'} s, earliest {first[0] if first else '-'} s, games with one {len(first)}"
              + f"  errors {sum(r['err'] for r in g)}  no winner {sum(1 for r in g if r['winner'] == 0)}")
    print(f"all: {tw} of {tg} ({100 * tw / max(1, tg):.0f} %)")

if __name__ == '__main__':
    main()
