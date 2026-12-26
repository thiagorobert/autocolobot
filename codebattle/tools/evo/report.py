#!/usr/bin/env python3
"""Round 32: what an evolution run did, from its state dir (games.jsonl, gens.jsonl, tree.jsonl, state.json).

  report.py <state dir> [<state dir> ...]

Per run: games, script errors, lengths, what was built, the river crossings and stuck seconds per generation, the
champions, and for every round-32 gene its value among the founders, in the last generation's better half and in the
last champion (a gene that selection cares about moves away from the founders' spread; one it ignores stays put).
"""
import collections, json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import evo

def q(l, p):
    l = sorted(l)
    return l[min(len(l) - 1, int(p * len(l)))] if l else float('nan')

def run(d):
    st = json.load(open(os.path.join(d, 'state.json')))
    games = [json.loads(x) for x in open(os.path.join(d, 'games.jsonl')) if x.strip()]
    gens = [json.loads(x) for x in open(os.path.join(d, 'gens.jsonl'))] if os.path.exists(os.path.join(d, 'gens.jsonl')) else []
    tree = {}
    for x in open(os.path.join(d, 'tree.jsonl')):
        t = json.loads(x); tree[t['id']] = t
    born = lambda i: tree[i]['born'] if i in tree else None
    print(f"# {d}\n")
    print(f"Generations scored: {len(gens)}; games {len(games)}; with a script error {sum(1 for g in games if g.get('err'))}; "
          f"Phazer switch {'on' if st.get('phazer') else 'off'}; teams ever made {len(tree)}.")
    dec = [g for g in games if g['reason'] not in ('none', 'crash') and g['winner']]
    ts = [g['t'] for g in dec if g['t']]
    print(f"Decided {len(dec)}, no result at 1,500 s {sum(1 for g in games if g['reason'] == 'none')}; length quartiles "
          f"{q(ts, .25):.0f} / {q(ts, .5):.0f} / {q(ts, .75):.0f} s; under 120 s {100 * sum(t < 120 for t in ts) / max(1, len(ts)):.0f} %.")
    built = collections.Counter()
    for g in games:
        for k in ('1', '2', 1, 2):
            for c, _ in (g.get('built') or {}).get(k, []): built[c] += 1
    print('Units built: ' + ', '.join(f"{c} {n}" for c, n in built.most_common()))
    # crossings and stuck seconds by the generation of the evolved team that played (hand-written teams apart)
    by = collections.defaultdict(lambda: [0.0, 0.0, 0, 0, 0])
    for g in games:
        for side, who in (('1', g.get('a')), ('2', g.get('b'))):
            dm = (g.get('dumb') or {}).get(side)
            if not dm: continue
            k = 'hand-written' if isinstance(who, str) else born(who)
            c = by[k]; c[0] += dm[0]; c[1] += dm[1]; c[2] += dm[2]; c[3] += dm[3]; c[4] += 1
    print("\n| teams born in generation | team-games | stuck and aimless, s a game | slow or failed crossings, s a game | got over the bank |\n|---|---|---|---|---|")
    for k in sorted(by, key=lambda x: (isinstance(x, str), x if not isinstance(x, str) else 0)):
        c = by[k]
        print(f"| {k} | {c[4]} | {c[0] / c[4]:.1f} | {c[1] / c[4]:.1f} | {c[3]} of {c[2]}" + (f" ({100 * c[3] / c[2]:.0f} %)" if c[2] else '') + " |")
    print("\n| gen | champion | kind | fitness | opponents beaten | hand-written beaten | stuck + crossing s a game | strategy |\n|---|---|---|---|---|---|---|---|")
    for gn in gens:
        c = max(gn['pop'], key=lambda g: g['fit']); p = c['parts']
        print(f"| {gn['gen']} | Evo{c['id']} | {c['niche']} | {c['fit']} | {100 * p['breadth']:.0f} % of {p['opponents']} | {' '.join(p['beaten']) or '-'} | {p['stuck_s']} + {p['cross_s']} | {c['words']} |")
    if not gens: return
    first = gens[0]['pop']; last = sorted(gens[-1]['pop'], key=lambda g: -g['fit']); top = last[:len(last) // 2]; champ = last[0]
    print(f"\nGenes: founders with random genes ({sum(1 for g in first if any(k[0] in g['genome'] for k in evo.NEW['base']))} teams), the better half of generation {gens[-1]['gen']}, its champion Evo{champ['id']}.\n")
    print("| gene | default | founders (mean, spread) | better half (mean, spread) | champion |\n|---|---|---|---|---|")
    def vals(pop, kind, name):
        out = []
        for g in pop:
            gm = g['genome']
            if kind == 'base':
                if name in gm: out.append(gm[name])
            else:
                used = {gm['plan'][i] for i in range(len(gm['plan']))}
                for i in used:
                    t = gm['types'][i]
                    if t['role'] == kind and name in t: out.append(t[name])
        return out
    def ms(v):
        if not v: return '-'
        m = sum(v) / len(v); sd = (sum((x - m) ** 2 for x in v) / len(v)) ** 0.5
        return f"{m:.2f} ± {sd:.2f} (n {len(v)})"
    for kind in ('base', 'attack'):
        for g in evo.NEW[kind]:
            cv = vals([champ], kind, g[0])
            print(f"| {'builder' if kind == 'base' else 'attack unit'}: {g[0]} | {g[4]} | {ms(vals(first, kind, g[0]))} | {ms(vals(top, kind, g[0]))} | {', '.join(str(x) for x in cv) or 'default'} |")
    ch = collections.Counter()
    for g in top:
        gm = g['genome']
        for n in range(6): ch[evo.ucat(evo.unit_of(gm, n))] += 1
    print("\nFirst six units of the better half: " + ', '.join(f"{c} {n}" for c, n in ch.most_common()))
    print("\nThe last champion's line:\n")
    evo.lineage(d, champ['id'])
    print()

if __name__ == '__main__':
    for d in sys.argv[1:]: run(d)
