#!/usr/bin/env python3
"""(round 40) Do the best teams of a run beat each other in a circle?

  circle.py --state DIR [--top 8] [--jobs 4] [--seeds 1001,1337]

The best --top teams (the last scored generation by fitness, then the hall of fame; one per build order and unit set) play
each other and the five hand-written teams: every pairing on both sides, on the short and the long map (quick start),
per seed: 4 games a pairing and seed. DIR/circle.jsonl keeps the games (a second call plays only what is missing).
X "beats" Y when X wins at least 3 of every 4 games against it (75 %). Prints the table (row's wins / games against the
column), each team in words, and every circle of three (X beats Y beats Z beats X).
"""
import itertools, json, os, sys, time
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import evo

def main():
    a = sys.argv[1:]
    def opt(k, d=None): return a[a.index(k) + 1] if k in a else d
    state = os.path.abspath(opt('--state'))
    d = json.load(open(os.path.join(state, 'rules.json'))); evo.set_rules(d['rules'], d.get('fly'), d.get('phz'), d.get('lab'))
    if os.nice(0) < 19: os.nice(19 - os.nice(0))
    top = int(opt('--top', '8')); seeds = [int(x) for x in opt('--seeds', '1001').split(',')]
    last = [json.loads(l) for l in open(os.path.join(state, 'gens.jsonl'))][-1]
    s = json.load(open(os.path.join(state, 'state.json')))
    cand = sorted(last['pop'], key=lambda g: -g['fit'])
    teams, seen = [], set()
    for g in [dict(c['genome'], id=c['id'], fit=c['fit']) for c in cand] + list(reversed(s['hof'])):
        k = (tuple(g['plan']), g['loop'], tuple((t['role'], evo.ucat(t)) for t in g['types']), g['rush'], g['towers'])
        if k in seen or evo.ghash(g) in [evo.ghash(t) for t in teams]: continue
        seen.add(k); g = dict(g); g['name'] = 'Evo%d' % g['id']; teams.append(g)
        if len(teams) == top: break
    names = [t['name'] for t in teams] + [evo.HAND[h] for h in evo.HAND]
    ent = teams + list(evo.HAND)
    nm = lambda x: evo.HAND[x] if isinstance(x, str) else x['name']
    cf = os.path.join(state, 'circle.jsonl'); done = {}
    if os.path.exists(cf):
        for l in open(cf):
            r = json.loads(l); done[r['k']] = r
    jobs = []
    for x, y in itertools.combinations(ent, 2):
        if isinstance(x, str) and isinstance(y, str): continue
        for st in ('quick', 'long-quick'):
            for sd in seeds:
                for p, q in ((x, y), (y, x)):
                    k = f"{evo.ghash(p)}|{evo.ghash(q)}|{st}|{sd}"
                    if k not in done: jobs.append((k, p, q, st, sd))
    for st in ('quick', 'long-quick'): evo.template(state, st)
    stopf = os.environ.get('STOPF', '/nonexistent')
    def one(j):
        k, p, q, st, sd = j
        if os.path.exists(stopf): return None
        while os.getloadavg()[0] > float(os.environ.get('EVO_MAXLOAD', '13')): time.sleep(20)
        r = evo.play(state, p, q, st, sd, cost=True)
        return dict(k=k, a=nm(p), b=nm(q), start=st, seed=sd, winner=r['winner'], reason=r['reason'], t=r['t'], err=r['err'], built=r['built'],
                    lost=r.get('lost'), dumb=r.get('dumb'), twhit=r.get('twhit'), kills=r.get('kills'))
    with ThreadPoolExecutor(int(opt('--jobs', '4'))) as ex:
        for r in ex.map(one, jobs):
            if r is None: continue
            done[r['k']] = r
            with open(cf, 'a') as f: f.write(json.dumps(r) + '\n')
    w = {}; n = {}
    for r in done.values():
        if r['a'] not in names or r['b'] not in names: continue
        for me, ot, side in ((r['a'], r['b'], 1), (r['b'], r['a'], 2)):
            n[(me, ot)] = n.get((me, ot), 0) + 1; w[(me, ot)] = w.get((me, ot), 0) + (r['winner'] == side)
    print(f"Run {state}, rules {evo.rtag()}, seeds {seeds}; {len(done)} games, script errors {sum(r['err'] for r in done.values())}, no winner {sum(1 for r in done.values() if r['winner'] == 0)}\n")
    print('| wins / games | ' + ' | '.join(names) + ' | all |'); print('|' + '---|' * (len(names) + 2))
    for x in names[:len(teams)]:
        tw = sum(w.get((x, y), 0) for y in names); tn = sum(n.get((x, y), 0) for y in names)
        print(f"| **{x}** | " + ' | '.join('-' if x == y else f"{w.get((x, y), 0)}/{n.get((x, y), 0)}" for y in names) + f" | {tw}/{tn} ({100 * tw / max(1, tn):.0f} %) |")
    print()
    for t in teams: print(f"- {t['name']} (fitness {t.get('fit', '-')}, born generation {t.get('born', '?')}): {evo.words(t)}")
    beats = lambda x, y: n.get((x, y), 0) > 0 and w.get((x, y), 0) >= 0.75 * n[(x, y)]
    print('\nBeats (at least 3 of 4):')
    for x in names: print(f"- {x}: " + (', '.join(y for y in names if y != x and beats(x, y)) or 'nobody'))
    cyc = set()
    for x, y, z in itertools.permutations(names, 3):
        if beats(x, y) and beats(y, z) and beats(z, x) and x == min(x, y, z): cyc.add((x, y, z))
    print(f"\nCircles of three: {len(cyc)}")
    for c in sorted(cyc, key=lambda c: sum(1 for x in c if x in evo.HAND.values())):
        print('- ' + ' beats '.join(c) + ' beats ' + c[0] + '  (' + ', '.join(f"{w[(p, q)]}/{n[(p, q)]}" for p, q in ((c[0], c[1]), (c[1], c[2]), (c[2], c[0]))) + ')')

if __name__ == '__main__':
    main()
