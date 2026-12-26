#!/usr/bin/env python3
"""Round 31 (brief 54): install one of the variety sample games into a save dir. Programs only: the stock level, save,
referee and engine; a sample team is Blitz's base (the copy with the plan hooks, evo/ai) told which units to build, and
the new unit programs in variety/ai.

  CB_SAVEDIR=<dir>/codebattle/save install_variety.py <game> [key=value ...]     # games: games.json
  install_variety.py --list

A team is {"name", "plan": [unit kinds, repeated for ever], "rush": 0|1 (the first unit takes the loose cell at once),
"air": 0|1 (answer an enemy flyer with a flyer of our own)} or a stock team's letter (A Blitz, B Hawk, C Thieves,
R Rush, W Skyrush). Unit kinds: mortar (PhazerShooter, cb_v_mortar.txt), escort (the same as the Thumper's escort),
thumper (Thumper, cb_v_thumper.txt),
wheeled / tracked / legged (that shooter with Blitz's unit program), flyer (WingedShooter, Hawk's flyer program).
key=value overrides a field of the game, e.g. t2=B seed=1003 start=stock t1.plan=mortar,thumper; swap=1 swaps the sides.
"""
import json, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CB = os.path.dirname(HERE)
GAMES = json.load(open(os.path.join(HERE, 'games.json')))
KINDS = {'mortar': ('PhazerShooter', 'cb_v_mortar.txt', 'CB_V_Mortar'), 'thumper': ('Thumper', 'cb_v_thumper.txt', 'CB_V_Thumper'),
         'escort': ('PhazerShooter', 'cb_v_mortar.txt', 'CB_V_Mortar', {'VmEscort': 1}),
         'wheeled': ('WheeledShooter', None, None), 'tracked': ('TrackedShooter', None, None), 'legged': ('LeggedShooter', None, None),
         'flyer': ('WingedShooter', None, None)}

def knob(s, name, val):
    s2, n = re.subn(r'^((?:int|float|bool|string) %s\(\) \{ return )[^;]*;' % name, lambda m: m.group(1) + str(val) + ';', s, flags=re.M)
    if n != 1: raise SystemExit('install_variety: knob %s not found once (%d)' % (name, n))
    return s2

def rep(s, a, b):
    if a not in s: raise SystemExit('install_variety: text not found: ' + a)
    return s.replace(a, b)

def write_team(ai, k, g):
    rd = lambda f: open(os.path.join(ai, f), encoding='latin-1').read()
    wr = lambda f, s: open(os.path.join(ai, f), 'w', encoding='latin-1').write(s)
    progs = {}
    for kind in dict.fromkeys(g['plan']):
        cat, src, entry = KINDS[kind][:3]
        fn = 'cb_v%d_%s.txt' % (k, kind)
        if src:      # a round 31 unit program: its own copy per team (an entry name is global)
            s = open(os.path.join(HERE, 'ai', src), encoding='latin-1').read().replace(entry, 'CB_V%d_%s' % (k, kind.capitalize()))
            for kn, v in (KINDS[kind][3] if len(KINDS[kind]) > 3 else {}).items(): s = knob(s, kn, v)
        elif kind == 'flyer':
            s = rd('cb_b_flyer.txt').replace('CB_B_Flyer', 'CB_V%d_Flyer' % k).replace('CBUNIT side=B ', 'CBUNIT side=V ')
        else:
            s = rd('cb_a_shooter.txt').replace('CB_A_Shooter', 'CB_V%d_%s' % (k, kind.capitalize())).replace('CBUNIT side=A ', 'CBUNIT side=V ')
        wr(fn, s)
        progs[kind] = (cat, 'ai/' + fn)
    L = len(g['plan'])
    cat = 'n = n %% %d; ' % L + ' '.join('if (n == %d) return %s;' % (n, progs[u][0]) for n, u in enumerate(g['plan'])) + ' return WheeledShooter;'
    prg = 'n = n %% %d; ' % L + ' '.join('if (n == %d) return "%s";' % (n, progs[u][1]) for n, u in enumerate(g['plan'])) + ' return BzUnitProg();'
    s = rd('cb_a_base.txt')
    for a, b in (('"CBA ', '"CBV '), (', "CBA")', ', "CBV")'), ('side=A strategy=blitz', 'side=V strategy=' + g['name']),
                 ('CB_A_Base', 'CB_V%d_Base' % k),
                 ('int BzPlanCat(int n) { return WheeledShooter; }', 'int BzPlanCat(int n) { ' + cat + ' }'),
                 ('string BzPlanProg(int n) { return BzUnitProg(); }', 'string BzPlanProg(int n) { ' + prg + ' }')):
        s = rep(s, a, b)
    # the builder must know the new bodies as "a unit of ours waiting for its cell" (two copies: the base's and the shared pass's)
    old = "and o.category != LeggedShooter and o.category != WheeledGrabber) continue;"
    if s.count(old) != 2: raise SystemExit('install_variety: the waiting-unit test is not there twice')
    s = s.replace(old, "and o.category != LeggedShooter and o.category != WheeledGrabber and o.category != PhazerShooter and o.category != Thumper) continue;")
    first = progs[g['plan'][0]][0]
    for kn, v in (('BzPlan', 1), ('BzRush', int(g.get('rush', 0))), ('BzRushCat', first), ('BzAirAnswer', int(g.get('air', 1)))):
        s = knob(s, kn, v)
    wr('cb_v%d_base.txt' % k, s)
    return 'cb_v%d_base.txt' % k

def main():
    a = sys.argv[1:]
    if not a or a[0] == '--list':
        for n, g in GAMES.items(): print(n, '-', g['label'])
        return
    g = json.loads(json.dumps(GAMES[a[0]]))
    for kv in a[1:]:
        k, v = kv.split('=', 1)
        if '.' in k:
            t, f = k.split('.'); g[t][f] = v.split(',') if f == 'plan' else (int(v) if v.isdigit() else v)
        else: g[k] = int(v) if v.isdigit() else v
    if g.get('swap'): g['t1'], g['t2'] = g['t2'], g['t1']     # swap=1: the sample team plays north (Red)
    save = os.environ['CB_SAVEDIR']
    env = dict(os.environ, CB_AI_OVERLAY=os.path.join(CB, 'evo', 'ai'))
    subprocess.run([os.path.join(CB, 'tools', 'install_cb.sh'), g['start'] + '-A1'], env=env, check=True, stdout=subprocess.DEVNULL)
    ai = os.path.join(save, 'ai')
    base = [('cb_%s_base.txt' % t.lower()) if isinstance(t, str) else write_team(ai, k + 1, t) for k, t in enumerate((g['t1'], g['t2']))]
    sav = os.path.join(save, 'savegame', 'thiago', 'saveTropica3', 'data.sav')
    s = open(sav, encoding='latin-1').read()
    s, n1 = re.subn(r'(id=1001 .*script1=")[^"]*', lambda m: m.group(1) + base[0], s)
    s, n2 = re.subn(r'(id=2001 .*script1=")[^"]*', lambda m: m.group(1) + base[1], s)
    if n1 != 1 or n2 != 1: raise SystemExit('install_variety: the save has no builder 1001 / 2001')
    s = re.sub(r'^Title text="[^"]*"', 'Title text="Code battle %s"' % a[0], s, flags=re.M)
    open(sav, 'w', encoding='latin-1').write(s)
    print('installed', a[0], 'into', save, '(' + ' vs '.join(base) + ')')

if __name__ == '__main__':
    main()
