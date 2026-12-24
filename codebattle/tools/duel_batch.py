#!/usr/bin/env python3
"""Play a batch of duels headless on the WASM engine under Node, several at a time, and score them.

  duel_batch.py --out <dir> --variants quick-A1,quick-B1 --seeds 1001-1020 [--jobs 4] [--trace] [--env K=V ...]
  duel_batch.py --score <dir>            # only the tables, from the logs already there

The engine is the page's (web/build.sh engine: $BUILD_DIR/engine/colobot-node.js), with the page's settings (fixed step
5/1024 s, the duel's camera director), so a seed plays the same duel as on the duel page (seed 1001, quick-A1 = the
page's default game). COLOBOT_FIXED_FRAME=1/60 only drops the real-time pacing: ~7 s per game instead of ~70.
Each game gets its own save dir (codebattle/tools/install_cb.sh <variant>; the --env switches reach it too, e.g.
FODELAY=0); the data dir is $BUILD_DIR/stage-duel/data (web/build.sh duel), whose ai/ and level the save dir overrides.
Needs: NODE (a Node >= 22, e.g. the emsdk's) and BUILD_DIR in the environment. Logs: <out>/<variant>-<seed>.log.
Times in the tables are the log's "time:" (game-s; the referee's own t= in CBRESULT runs ~2 s behind it), except the
end, which is the referee's t=.
--trace: COLOBOT_UNITTRACE=1 (the ACTR / ACHIT lines for tools/pauses.py; ~12 MB per game).
"""
import os, re, subprocess, sys, shutil, collections
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cbrules                                                   # the duel's default rules, unless COLOBOT_RULES is set
STRAT = {'A': 'Blitz', 'B': 'Hawk', 'C': 'Thieves', 'R': 'Rush', 'W': 'Skyrush'}

def seeds_of(spec):
    out = []
    for part in spec.split(','):
        if '-' in part:
            a, b = part.split('-'); out += list(range(int(a), int(b) + 1))
        else: out.append(int(part))
    return out

def play(job):
    out, variant, seed, trace, extra = job
    log = os.path.join(out, f"{variant}-{seed}.log")
    if os.path.exists(log) and 'CBRESULT' in open(log, errors='replace').read(): return log
    run = os.path.join(out, 'run', f"{variant}-{seed}")
    save = os.path.join(run, 'codebattle', 'save')
    shutil.rmtree(run, ignore_errors=True)
    os.makedirs(save)
    env = dict(os.environ); env.update(extra); env['CB_SAVEDIR'] = save
    cbrules.apply(env)                                           # installer and engine get the same rules
    subprocess.run([os.path.join(HERE, 'install_cb.sh'), variant], env=env, check=True, stdout=subprocess.DEVNULL)
    env.update(COLOBOT_FIXED_FRAME='1/60', COLOBOT_SEED=str(seed), COLOBOT_AUTOCAM='duel', COLOBOT_AUTOCAM_INTRO='15',
               COLOBOT_FIXED_STEP='0.0048828125')
    if trace: env['COLOBOT_UNITTRACE'] = '1'
    b = os.environ['BUILD_DIR']
    with open(log, 'w') as f:
        subprocess.run(['nice', '-n', '10', os.environ['NODE'], os.path.join(b, 'engine', 'colobot-node.js'),
                        '--runscene', 'missions303', '--autocolobot', '-headless', '--datadir',
                        os.path.join(b, 'stage-duel', 'data'), '--savedir', save, '--loglevel', 'info'],
                       env=env, stderr=f, stdout=subprocess.DEVNULL, cwd=run, timeout=1800)
    shutil.rmtree(run, ignore_errors=True)
    return log

SHOOT = ('WheeledShooter', 'TrackedShooter', 'WingedShooter', 'LeggedShooter')

def score(log):
    """One game's facts from its log."""
    r = dict(log=os.path.basename(log), variant=None, seed=None, winner=0, reason='none', t=None, side={}, built={},
             powered={}, firstkill=None, firstkillcat=None, grabdead={}, errors=0, shots={})
    m = re.match(r'(.*)-(\d+)\.log$', os.path.basename(log))
    if m: r['variant'], r['seed'] = m.group(1), int(m.group(2))
    cat = {}
    for line in open(log, errors='replace'):
        if 'ACTR' in line or 'ACHIT' in line: continue
        if 'script error' in line or 'CScript::' in line: r['errors'] += 1
        m = re.search(r'time: ([\d.]+), msg: (.*)', line)
        if not m: continue
        t, tx = float(m.group(1)), m.group(2)
        if tx.startswith('CBTEAM'):
            mm = re.search(r'team=(\d) side=(\w)', tx); r['side'][int(mm.group(1))] = mm.group(2)
        elif tx.startswith('CBBUILT'):
            mm = re.search(r'team=(\d) id=(\d+) cat=(\w+)', tx)
            if mm.group(3) in SHOOT: r['built'].setdefault(int(mm.group(1)), t)
        elif ' unit powered' in tx:
            mm = re.search(r'team=(\d)', tx); r['powered'].setdefault(int(mm.group(1)), t)
        elif tx.startswith('CBLOST'):
            mm = re.search(r'team=(\d) id=(\d+) cat=(\w+)', tx)
            tm, c = int(mm.group(1)), mm.group(3)
            if tm in (1, 2):
                if r['firstkill'] is None: r['firstkill'], r['firstkillcat'] = t, f"T{tm} {c}"
                if int(mm.group(2)) in (1001, 2001): r['grabdead'][tm] = t
        elif 'firstshot' in tx:
            mm = re.search(r'^CB(\w) ', tx)
            if mm: r['shots'].setdefault(mm.group(1), t)
        elif tx.startswith('CBRESULT'):
            mm = re.search(r'winner=(\d) reason=([\w-]+).* t=([\d.]+)', tx)
            r['winner'], r['reason'], r['t'] = int(mm.group(1)), mm.group(2), float(mm.group(3))
    return r

def med(l):
    l = sorted(x for x in l if x is not None)
    return None if not l else l[len(l) // 2] if len(l) % 2 else (l[len(l) // 2 - 1] + l[len(l) // 2]) / 2

def f1(x): return '-' if x is None else f"{x:.0f}"

def tables(out, verbose=True):
    games = [score(os.path.join(out, f)) for f in sorted(os.listdir(out)) if f.endswith('.log')]
    games = [g for g in games if g['variant']]
    if verbose:
        print("variant seed winner reason t | first shooter built T1/T2 | powered T1/T2 | first kill | grabber dead T1/T2")
        for g in games:
            w = '-' if g['winner'] == 0 else f"T{g['winner']} {STRAT.get(g['side'].get(g['winner']), '?')}"
            print(f"{g['variant']} {g['seed']} {w} {g['reason']} {f1(g['t'])} | {f1(g['built'].get(1))}/{f1(g['built'].get(2))} | "
                  f"{f1(g['powered'].get(1))}/{f1(g['powered'].get(2))} | {f1(g['firstkill'])} {g['firstkillcat'] or ''} | "
                  f"{f1(g['grabdead'].get(1))}/{f1(g['grabdead'].get(2))}" + (f" ERR{g['errors']}" if g['errors'] else ''))
    print("\nper variant: N | team-1 (south, Blue) wins | team-2 wins | none | median end | median first kill | distinct outcomes")
    byv = collections.defaultdict(list)
    for g in games: byv[g['variant']].append(g)
    pair = collections.defaultdict(lambda: collections.Counter())
    pfk = collections.defaultdict(list)
    for v, gs in byv.items():
        s1 = STRAT.get(gs[0]['side'].get(1), '?'); s2 = STRAT.get(gs[0]['side'].get(2), '?')
        w1 = sum(g['winner'] == 1 for g in gs); w2 = sum(g['winner'] == 2 for g in gs)
        distinct = len(set((g['winner'], round((g['t'] or 0) / 3)) for g in gs))
        print(f"{v}: N={len(gs)} | {s1} {w1} | {s2} {w2} | {len(gs) - w1 - w2} | {f1(med([g['t'] for g in gs]))} s | "
              f"{f1(med([g['firstkill'] for g in gs]))} s | {distinct}")
        key = tuple(sorted((s1, s2)))
        pair[key][s1] += w1; pair[key][s2] += w2; pair[key]['N'] += len(gs)
        pair[key]['south'] += w1; pair[key]['north'] += w2
        pfk[key] += [g['firstkill'] for g in gs]
        pair[key]['nokill'] += sum(g['firstkill'] is None and g['winner'] != 0 for g in gs)
    # (round 8) "no kill": games that ended with a winner although nothing was destroyed (a builder's cell ran flat)
    print("\nper pairing (both sides): N | wins | by side | median first kill | ended without a kill")
    for key, c in pair.items():
        a, b = key
        print(f"{a} vs {b}: N={c['N']} | {a} {c[a]} / {b} {c[b]}" + ("" if a != b else " (mirror)")
              + f" | south {c['south']} / north {c['north']} | {f1(med(pfk[key]))} s | {c['nokill']}")
    return games

def main():
    a = sys.argv[1:]
    def opt(k, d=None): return a[a.index(k) + 1] if k in a else d
    if '--score' in a:
        tables(opt('--score'), '--quiet' not in a); return
    out = os.path.abspath(opt('--out'))
    os.makedirs(out, exist_ok=True)
    extra = {}
    for i, x in enumerate(a):
        if x == '--env': k, v = a[i + 1].split('=', 1); extra[k] = v
    jobs = [(out, v, s, '--trace' in a, extra) for v in opt('--variants').split(',') for s in seeds_of(opt('--seeds'))]
    with ThreadPoolExecutor(int(opt('--jobs', '4'))) as ex:
        list(ex.map(play, jobs))
    tables(out, '--quiet' not in a)

if __name__ == '__main__':
    main()
