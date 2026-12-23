#!/usr/bin/env python3
"""The live page's match table (schedule.json): which duels the channel shows, in which order, and how each ends.

  make_schedule.py play  --out <dir> [--seeds 2101-2106] [--jobs 4]     # play the candidate games on the instrument
  make_schedule.py table --out <dir> --json schedule.json [--count 96]  # pick and order the matches, write the table
  make_schedule.py check --out <dir> --json schedule.json [--n 6]       # replay n table entries, compare the lines

The live page (live.html + live-schedule.js) derives the match on air from the UTC clock, so it has to know how long
every match lasts before anybody has watched it. A duel is the same game for a seed on every machine (the fixed step),
so each candidate is played once here, headless on the page's own engine under Node (as codebattle/tools/duel_batch.py
does), and the table keeps its seed, its end (game-s) and the referee's result line. The page checks the line it sees
at the end of a match against the table's and says so when they differ (acweb.live.mismatch).

Candidates: every game of the duel page's picker that has two sides to pick from: the quick-start games on both maps
(quick-*, long-quick-*) and the evolved teams' games (codebattle/evo/games), each with several seeds; the from-scratch
games (stock-*) are left out: their build-up alone is three minutes. Kept: games with a winner, without script errors,
that end between --min and --max game-s.

Needs NODE and BUILD_DIR in the environment (BUILD_DIR/engine/colobot-node.js, BUILD_DIR/stage-duel/data: build.sh
engine, duel). The table records the git trees of codebattle/ and of the engine's sources it was played on; build.sh
live refuses a table whose trees are not the checkout's (--force-stale: a warning instead).
"""
import argparse
import hashlib
import json
import os
import random
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
CB = os.path.join(ROOT, 'codebattle')

# The hand-written teams (the variant's two letters; "A1" / "B1" = Blitz vs Hawk / Hawk vs Blitz) and the evolved ones:
# the name on the card and one line on how the team plays (codebattle/README.md, result-r11).
TEAMS = {
    'A': ('Blitz', 'Ground rush: wheeled shooters, straight across the river'),
    'B': ('Hawk', 'Economy first, a guard at home, then flyers'),
    'C': ('Thieves', 'Opens with a heist: steals the enemy\'s power cells'),
    'R': ('Rush', 'A tracked shooter before the power plant'),
    'W': ('Skyrush', 'A flyer before the power plant'),
}
EVOLVED = {
    'Fleet': 'Evolved: economy first, then flyers only',
    'Dart': 'Evolved: low flyers, straight at the enemy builder',
    'Vanguard': 'Evolved: a wheeled shooter first, then a flyer and a flank',
}
QUICK = 'quick-A1 quick-B1 quick-CA quick-BC quick-RA quick-BR quick-RC quick-WA quick-BW quick-WR'.split()


def evo_games():
    d = os.path.join(CB, 'evo', 'games')
    return sorted(n for n in os.listdir(d) if os.path.isfile(os.path.join(d, n, 'game.json'))) if os.path.isdir(d) else []


def sides(variant):
    """(blue, red, map): each side {name, style, evolved}."""
    gj = os.path.join(CB, 'evo', 'games', variant, 'game.json')
    if os.path.isfile(gj):
        g = json.load(open(gj))

        def side(x):
            if isinstance(x, dict):
                return {'name': x['name'], 'style': EVOLVED.get(x['name'], 'Evolved team'), 'evolved': True}
            return {'name': TEAMS[x][0], 'style': TEAMS[x][1], 'evolved': False}
        return side(g['a']), side(g['b']), 'stock'
    m = re.match(r'(long-)?(?:quick|stock)-(\w)(\w)$', variant)
    a, b = m.group(2), m.group(3)
    if b == '1':
        a, b = ('A', 'B') if a == 'A' else ('B', 'A')
    mk = lambda x: {'name': TEAMS[x][0], 'style': TEAMS[x][1], 'evolved': False}
    return mk(a), mk(b), 'long' if m.group(1) else 'stock'


def seeds_of(spec):
    out = []
    for part in spec.split(','):
        if '-' in part:
            a, b = part.split('-')
            out += list(range(int(a), int(b) + 1))
        else:
            out.append(int(part))
    return out


def install(variant, save):
    """What build.sh's install_duel puts into the pack / a variant file, into a save dir (searched before the data)."""
    gj = os.path.join(CB, 'evo', 'games', variant, 'game.json')
    if os.path.isfile(gj):
        subprocess.run([sys.executable, os.path.join(CB, 'tools', 'evo', 'evo.py'), 'install', '--state',
                        os.path.join(os.path.dirname(os.path.dirname(save)), 'state'), '--game', gj, '--out', save],
                       check=True, stdout=subprocess.DEVNULL)
    else:
        env = dict(os.environ)
        env['CB_SAVEDIR'] = save
        subprocess.run([os.path.join(CB, 'tools', 'install_cb.sh'), variant], env=env, check=True, stdout=subprocess.DEVNULL)


def play(job):
    out, variant, seed = job
    log = os.path.join(out, '%s-%d.log' % (variant, seed))
    if os.path.exists(log) and 'CBRESULT' in open(log, errors='replace').read():
        return log
    run = os.path.join(out, 'run', '%s-%d' % (variant, seed))
    save = os.path.join(run, 'codebattle', 'save')
    shutil.rmtree(run, ignore_errors=True)
    os.makedirs(save)
    install(variant, save)
    env = dict(os.environ)
    # the page's game: the fixed step, the duel's director; the live page starts without the intro (the same game)
    env.update(COLOBOT_FIXED_FRAME='1/60', COLOBOT_SEED=str(seed), COLOBOT_AUTOCAM='duel', COLOBOT_AUTOCAM_INTRO='0',
               COLOBOT_FIXED_STEP='0.0048828125')
    b = os.environ['BUILD_DIR']
    with open(log, 'w') as f:
        subprocess.run(['nice', '-n', '10', os.environ['NODE'], os.path.join(b, 'engine', 'colobot-node.js'),
                        '--runscene', 'missions303', '--autocolobot', '-headless', '--datadir',
                        os.path.join(b, 'stage-duel', 'data'), '--savedir', save, '--loglevel', 'info'],
                       env=env, stderr=f, stdout=subprocess.DEVNULL, cwd=run, timeout=1800)
    shutil.rmtree(run, ignore_errors=True)
    return log


def facts(log):
    """One game's facts from its log: the referee's line, the game time of the result, counts for the picking."""
    r = {'errors': 0, 'line': None, 'end': None, 'winner': 0, 'reason': 'none', 'built': 0, 'lost': 0}
    for line in open(log, errors='replace'):
        if 'script error' in line or 'CScript::' in line:
            r['errors'] += 1
        m = re.search(r'time: ([\d.]+), msg: (.*)', line)
        if not m:
            continue
        t, tx = float(m.group(1)), m.group(2).rstrip()
        if tx.startswith('CBBUILT'):
            r['built'] += 1
        elif tx.startswith('CBLOST'):
            r['lost'] += 1
        elif tx.startswith('CBRESULT'):
            mm = re.search(r'winner=(\d) reason=([\w-]+).* t=([\d.]+) ', tx)
            r.update(line=tx, end=t, winner=int(mm.group(1)), reason=mm.group(2), reft=float(mm.group(3)))
    return r


def tree(path):
    return subprocess.run(['git', '-C', ROOT, 'rev-parse', 'HEAD:' + path], check=True, capture_output=True, text=True).stdout.strip()


def candidates(a):
    names = QUICK + ['long-' + v for v in QUICK] + evo_games()
    return [(v, s) for v in names for s in seeds_of(a.seeds)]


def cmd_play(a):
    os.makedirs(a.out, exist_ok=True)
    jobs = [(a.out, v, s) for v, s in candidates(a)]
    done = 0
    with ThreadPoolExecutor(max_workers=a.jobs) as ex:
        for log in ex.map(play, jobs):
            done += 1
            if done % 10 == 0 or done == len(jobs):
                print('played %d of %d' % (done, len(jobs)), flush=True)


def cmd_table(a):
    games = []
    skipped = {'no result': 0, 'draw': 0, 'script errors': 0, 'too short': 0, 'too long': 0}
    for v, s in candidates(a):
        log = os.path.join(a.out, '%s-%d.log' % (v, s))
        if not os.path.exists(log):
            continue
        f = facts(log)
        why = ('no result' if f['line'] is None else 'draw' if f['winner'] not in (1, 2) else 'script errors' if f['errors']
               else 'too short' if f['end'] < a.min else 'too long' if f['end'] > a.max else None)
        if why:
            skipped[why] += 1
            continue
        blue, red, mp = sides(v)
        games.append({'variant': v, 'seed': s, 'map': mp, 'blue': blue, 'red': red, 'end': round(f['end'], 3),
                      'winner': f['winner'], 'reason': f['reason'], 'line': f['line'],
                      # a match worth a day's "featured" slot: a real fight (units built and lost) of some length
                      'feature': bool(150 <= f['end'] <= 480 and f['built'] >= 5 and f['lost'] >= 4)})
    # The same game twice (another seed, the same end to the tenth and the same counts) is one match.
    seen, uniq = set(), []
    for g in games:
        k = (g['variant'], re.sub(r'kod=\S+ ', '', g['line']))
        if k not in seen:
            seen.add(k)
            uniq.append(g)
    # The order: a fixed shuffle, then greedily never the same pairing twice in a row, the maps and the kinds of team
    # (hand-written, evolved) mixed, and no variant more often than its share.
    rnd = random.Random(a.shuffle)
    rnd.shuffle(uniq)
    per = {}
    pool = []
    cap = max(2, -(-a.count // max(1, len({g['variant'] for g in uniq}))) + 1)
    for g in uniq:
        if per.get(g['variant'], 0) < cap:
            per[g['variant']] = per.get(g['variant'], 0) + 1
            pool.append(g)
    order = []
    pair = lambda g: frozenset((g['blue']['name'], g['red']['name']))
    while pool and len(order) < a.count:
        last = order[-1] if order else None
        prev = order[-2] if len(order) > 1 else None

        def cost(g):
            c = 0
            if last is not None:
                c += 8 * (pair(g) == pair(last)) + 3 * (g['map'] == last['map']) + 2 * (g['variant'] == last['variant'])
                c += 2 * bool(pair(g) & pair(last))
            if prev is not None:
                c += 2 * (pair(g) == pair(prev)) + (g['map'] == prev['map'] == (last or g)['map'])
            return c
        best = min(range(len(pool)), key=lambda i: (cost(pool[i]), i))
        order.append(pool.pop(best))
    doc = {
        'version': 1,
        'name': 'autocolobot live',
        # the first match's intermission starts here; the cycle of matches repeats from it for good
        'epoch': a.epoch,
        'speed': a.speed,        # game-s per real second on air (the duel page's speed)
        'pre': a.pre,            # s before a match: "up next", the pick, the countdown
        'post': a.post,          # s after it: the result on the battlefield
        'tail': a.tail,          # game-s after the referee's line (the engine's own end comes a moment later)
        'pick': a.pick,          # s into a match while a side can still be picked
        'trees': {'codebattle': tree('codebattle'), 'engine': tree('autocolobot/colobot/src')},
        'matches': order,
    }
    json.dump(doc, open(a.json, 'w'), indent=1, sort_keys=True)
    secs = sum(a.pre + -(-(g['end'] + a.tail) // a.speed) + a.post for g in order)
    wins = {1: sum(g['winner'] == 1 for g in order), 2: sum(g['winner'] == 2 for g in order)}
    print('%d candidates with a usable result (%s), %d distinct, %d in the table' % (
        len(games), ', '.join('%d %s' % (n, k) for k, n in skipped.items()), len(uniq), len(order)))
    print('cycle: %d matches, %.1f h; Blue %d / Red %d; maps: %d stock, %d long; evolved in %d; featured-worthy %d; ends %d..%d game-s, median %d' % (
        len(order), secs / 3600, wins[1], wins[2], sum(g['map'] == 'stock' for g in order), sum(g['map'] == 'long' for g in order),
        sum(g['blue']['evolved'] or g['red']['evolved'] for g in order), sum(g['feature'] for g in order),
        min(g['end'] for g in order), max(g['end'] for g in order), sorted(g['end'] for g in order)[len(order) // 2]))
    print('table sha256 %s' % hashlib.sha256(open(a.json, 'rb').read()).hexdigest()[:12])


def cmd_check(a):
    doc = json.load(open(a.json))
    rnd = random.Random(7)
    picks = rnd.sample(doc['matches'], min(a.n, len(doc['matches'])))
    os.makedirs(a.out, exist_ok=True)
    bad = 0
    with ThreadPoolExecutor(max_workers=a.jobs) as ex:
        for g, log in zip(picks, ex.map(play, [(a.out, g['variant'], g['seed']) for g in picks])):
            f = facts(log)
            same = f['line'] == g['line'] and abs(f['end'] - g['end']) < 1e-3
            bad += not same
            print('%s %s seed %d: %s' % ('same' if same else 'DIFFERENT', g['variant'], g['seed'], (f['line'] or 'no result')[:60]))
    print('check: %d of %d equal to the table' % (len(picks) - bad, len(picks)))
    sys.exit(1 if bad else 0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['play', 'table', 'check'])
    ap.add_argument('--out', required=True, help='the logs\' dir')
    ap.add_argument('--json', default=os.path.join(HERE, 'schedule.json'))
    ap.add_argument('--seeds', default='2101-2106')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--count', type=int, default=96)
    ap.add_argument('--min', type=float, default=70, help='shortest match kept, game-s')
    ap.add_argument('--max', type=float, default=540, help='longest match kept, game-s')
    ap.add_argument('--shuffle', type=int, default=17)
    ap.add_argument('--epoch', default='2026-12-23T00:00:00Z')
    ap.add_argument('--speed', type=float, default=2)
    ap.add_argument('--pre', type=int, default=30)
    ap.add_argument('--post', type=int, default=20)
    ap.add_argument('--tail', type=float, default=4)
    ap.add_argument('--pick', type=int, default=30)
    ap.add_argument('--n', type=int, default=6)
    a = ap.parse_args()
    {'play': cmd_play, 'table': cmd_table, 'check': cmd_check}[a.cmd](a)


if __name__ == '__main__':
    main()
