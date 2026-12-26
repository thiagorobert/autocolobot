#!/usr/bin/env python3
"""The live page's match table (schedule.json): which duels the channel shows, in which order, and how each ends.

  make_schedule.py play   --out <dir> [--seeds 2101-2112] [--variants <regex>] [--jobs 3]   # play candidate games
  make_schedule.py table  --out <dir> [--json schedule.json] [--hours 25]                   # pick and order the matches
  make_schedule.py replay --out <dir> [--json schedule.json] [--update] [--n <sample>]      # does the table still hold?
  make_schedule.py report [--json schedule.json]                                            # what a table is like

The live page (live.html + live-schedule.js) derives the match on air from the UTC clock, so it has to know how long
every match lasts before anybody has watched it. A duel is the same game for a seed on every machine (the fixed step),
so each candidate is played once here, headless on the page's own engine under Node (as codebattle/tools/duel_batch.py
does), and the table keeps its seed, its end (game-s) and the referee's result line. The page checks the line it sees
at the end of a match against the table's and says so when they differ (aclive.mismatch).

Candidates (play): the quick-start games of every pairing of the five hand-written teams, each way round, on both maps
(quick-XY, long-quick-XY: 40 games), and the evolved teams' games (codebattle/evo/games), each with the seeds asked
for. The from-scratch games (stock-*) are left out: their build-up alone is three minutes. Nothing about a team or a
rule is changed anywhere: the table is a choice among games as they are.

The table (table) is made of matches worth picking a side in:
  - a game (two teams, each on its side, on one map) is shown only if either side can win it: both outcomes among its
    distinct games (--minority of each), the weaker side winning at least --natural of the games played;
    (int20) and only if that holds the other way round too: its mirror (the sides changed over) is not one-sided,
    and the weaker team wins at least --pooled of the games played both ways round;
  - in the table the weaker side of a game wins at least --share of its matches, and Blue and Red win the same number
    over the whole cycle (to one or two);
  - the maps take turns, two matches in a row never have the same two teams, and share a team as seldom as can be had;
  - the cycle is --hours long. A game is one (variant, seed); it may be shown --uses times a cycle, the second time at
    least --gap of the cycle after the first.
Kept: games with a winner, without script errors, that end between --min and --max game-s. The table records what was
played and what was left out (its "stats"; the page gets none of that).

After a change to the engine or to codebattle/ (replay): the table's games are played again on the checkout and compared
line by line. "replay: identical" = the table holds, and the trees it records are updated (nothing else); "replay: N
changed" lists them, exit 1; --update then takes the new results in the old order. The logs of one pair of trees are
kept in <out>/<codebattle tree>-<engine tree>/, so a run that was stopped (a STOP file named by $STOPF, Ctrl-C) goes on
where it was. build.sh replay is this command with the build's paths.

Needs NODE and BUILD_DIR in the environment (BUILD_DIR/engine/colobot-node.js, BUILD_DIR/stage-duel/data: build.sh
engine, duel, built from the checkout). build.sh live refuses a table whose trees are not the checkout's (LIVE_STALE=1:
a warning instead). $LIVE_NICE: the games' niceness (19).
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
sys.path.insert(0, os.path.join(CB, 'tools'))
import cbrules  # noqa: E402
cbrules.apply(os.environ)              # the duel's default rules (codebattle/rules/default) for the installer and the engine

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
    # (int19) round 44's three; what a viewer sees in the games shown (no Phazer is built in them, so none is named)
    'Column': 'Evolved: wheeled shooters, and a flyer of its own when it sees one',
    'Sky': 'Evolved: a flyer before the power plant, then more flyers',
    'Bank': 'Evolved: a wheeled shooter first, firing from the river bank',
    # (int20) the table's new teams, as they play under the public rules (codebattle/README.md, int20)
    'Relay': 'Evolved: a wheeled shooter first, then flyers two at a time',
    'Fort': 'Built by hand: wheeled shooters, and two defence towers at home',
    'Keep': 'Evolved: flyers, and two defence towers at home',
    'Swarm': 'Evolved: flyers from the first minute, nothing else',
    'Mender': 'Evolved: wheeled shooters and Phazers, and a repair centre',
}
# Every pairing of the five hand-written teams, each way round (Blue and Red swapped is another game: the bases differ).
PAIRS = 'A1 B1 AC CA BC CB AR RA BR RB CR RC AW WA BW WB CW WC RW WR'.split()
QUICK = ['quick-' + p for p in PAIRS]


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
        return side(g['a']), side(g['b']), 'long' if g.get('start', '').startswith('long-') else 'stock'   # (int20) an evolved game on the long map
    m = re.match(r'(long-)?(?:quick|stock)-(\w)(\w)$', variant)
    a, b = m.group(2), m.group(3)
    if b == '1':
        a, b = ('A', 'B') if a == 'A' else ('B', 'A')
    mk = lambda x: {'name': TEAMS[x][0], 'style': TEAMS[x][1], 'evolved': False}
    return mk(a), mk(b), 'long' if m.group(1) else 'stock'


def mirror(variant):
    """(int20) The same two teams on the same map with the sides changed over, or None: quick-BR <-> quick-RB, an
    evolved game's "mirror" (its game.json)."""
    gj = os.path.join(CB, 'evo', 'games', variant, 'game.json')
    if os.path.isfile(gj):
        return json.load(open(gj)).get('mirror')
    m = re.match(r'((?:long-)?quick-)(\w)(\w)$', variant)
    if not m:
        return None
    a, b = m.group(2), m.group(3)
    if b == '1':
        return m.group(1) + ('B1' if a == 'A' else 'A1')
    v = m.group(1) + b + a
    return m.group(1) + {'AB': 'A1', 'BA': 'B1'}.get(b + a, b + a) if v not in (m.group(1) + 'AB', m.group(1) + 'BA') else m.group(1) + {'AB': 'A1', 'BA': 'B1'}[b + a]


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


def game_env(variant, state):
    """(int19) The engine's variables for an evolved game kept with trial rules (its game.json's "rules"); else {}."""
    gj = os.path.join(CB, 'evo', 'games', variant, 'game.json')
    if not os.path.isfile(gj) or not json.load(open(gj)).get('rules'):
        return {}
    return json.loads(subprocess.check_output([sys.executable, os.path.join(CB, 'tools', 'evo', 'evo.py'), 'gameenv',
                                               '--state', state, '--game', gj]))


def play(job):
    out, variant, seed = job
    if STOP and os.path.exists(STOP):
        return None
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
    env.update(game_env(variant, os.path.join(out, 'run', 'state')))
    b = os.environ['BUILD_DIR']
    with open(log, 'w') as f:
        subprocess.run(['nice', '-n', NICE, os.environ['NODE'], os.path.join(b, 'engine', 'colobot-node.js'),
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


STOP = os.environ.get('STOPF', '')     # a file whose appearance stops a batch between two games (the logs stay: resumable)
NICE = os.environ.get('LIVE_NICE', '19')


def tree(path):
    return subprocess.run(['git', '-C', ROOT, 'rev-parse', 'HEAD:' + path], check=True, capture_output=True, text=True).stdout.strip()


def trees():
    return {'codebattle': tree('codebattle'), 'engine': tree('autocolobot/colobot/src')}


def logdir(a, t=None):
    """The logs of one pair of trees (the programs', the engine's): a game played on other trees is another game."""
    t = t or trees()
    d = os.path.join(a.out, '%s-%s' % (t['codebattle'][:8], t['engine'][:8]))
    os.makedirs(d, exist_ok=True)
    return d


def variants(a):
    names = QUICK + ['long-' + v for v in QUICK] + evo_games()
    return [v for v in names if re.search(a.variants, v)] if a.variants else names


def candidates(a):
    return [(v, s) for s in seeds_of(a.seeds) for v in variants(a)]


def batch(d, pairs, jobs, what):
    """Play (variant, seed) pairs that have no finished log in d yet. False when the STOP file ended it early."""
    todo = [(d, v, s) for v, s in pairs]
    done = 0
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        for log in ex.map(play, todo):
            if log is None:
                continue
            done += 1
            if done % 20 == 0 or done == len(todo):
                print('%s: %d of %d' % (what, done, len(todo)), flush=True)
    if done < len(todo):
        print('%s: stopped by %s after %d of %d (run it again to go on: finished games are kept)' % (what, STOP, done, len(todo)), flush=True)
    return done == len(todo)


def cmd_play(a):
    batch(logdir(a), candidates(a), a.jobs, 'played')


def usable(a):
    """Every finished game in this checkout's log dir that the channel could show -> (games, skipped, played)."""
    d = logdir(a)
    games, skipped, played = [], {'no result': 0, 'draw': 0, 'script errors': 0, 'too short': 0, 'too long': 0, 'stuck robot': 0}, 0
    # (int17) games not to show: <log dir>/stuck.txt, one "<variant>-<seed>" a line (a robot that looked stuck for 10 s
    # or more: live/stuck_screen.py writes it from the games' unit traces with codebattle/tools/dumb.py)
    sf = os.path.join(d, 'stuck.txt')
    stuck = set(open(sf).read().split()) if os.path.isfile(sf) else set()
    for name in sorted(os.listdir(d)):
        m = re.match(r'(.+)-(\d+)\.log$', name)
        if not m or (a.variants and not re.search(a.variants, m.group(1))):
            continue
        v, s = m.group(1), int(m.group(2))
        f = facts(os.path.join(d, name))
        played += 1
        why = ('no result' if f['line'] is None else 'draw' if f['winner'] not in (1, 2) else 'script errors' if f['errors']
               else 'too short' if f['end'] < a.min else 'too long' if f['end'] > a.max
               else 'stuck robot' if name[:-4] in stuck else None)
        if why:
            skipped[why] += 1
            continue
        games.append(entry(v, s, f))
    return games, skipped, played


def entry(v, s, f):
    blue, red, mp = sides(v)
    return {'variant': v, 'seed': s, 'map': mp, 'blue': blue, 'red': red, 'end': round(f['end'], 3),
            'winner': f['winner'], 'reason': f['reason'], 'line': f['line'],
            # a match worth a day's "featured" slot: a real fight (units built and lost) of some length
            'feature': bool(150 <= f['end'] <= 480 and f['built'] >= 5 and f['lost'] >= 4)}


def pair(g):
    return frozenset((g['blue']['name'], g['red']['name']))


def slot_s(a, g):
    return a.pre + -(-(g['end'] + a.tail) // a.speed) + a.post


def weight(a, v):
    nat = getattr(a, 'played_odds', {}).get(v)
    if not a.close or not nat or not sum(nat):
        return 1.0
    return max(2.0 * min(nat) / sum(nat), 0.05) ** a.close


def select(a, by, quota, rnd):
    """quota matches per map from the games worth a pick (by: variant -> {1: [Blue's wins], 2: [Red's wins]}).

    Every game of the channel is one where either side can win: a variant (two teams, each on its side, on one map) is
    taken only with both outcomes among its games, and in the table neither side of it wins less than --share of its
    matches. A game is used at most --uses times a cycle. The slots are spread evenly over the variants of a map
    (those with few wins of their weaker side get fewer), and Blue's and Red's wins are evened out over the whole.
    """
    full, plan = True, []
    for mp in ('stock', 'long'):
        vs = sorted(v for v in by if by[v]['map'] == mp)
        cap = {}
        for v in vs:
            nb, nr = len(by[v][1]) * a.uses, len(by[v][2]) * a.uses
            cap[v] = min(nb + nr, int(min(nb, nr) / a.share))
        n = dict.fromkeys(vs, 0)
        left = max(quota - getattr(a, 'guest_maps', {}).get(mp, 0), 0)   # (int18) a map's guest matches count in its quota
        while left > 0:                           # one more slot at a time to the variant with the fewest so far
            open_ = [v for v in vs if n[v] < cap[v]]
            if not open_:
                full = False
                break
            # (int18) --close: a game's share of the slots grows with how close it was when played (2 x the weaker
            # side's part of the games played, to the power --close; 0 = every game the same share, as before)
            v = min(open_, key=lambda v: ((n[v] + 1) / weight(a, v), -cap[v], v))
            n[v] += 1
            left -= 1
        for v in vs:
            if n[v]:
                nb, nr = len(by[v][1]) * a.uses, len(by[v][2]) * a.uses
                weak = int(-(-n[v] * a.share // 1))
                lo, hi = max(n[v] - nr, weak), min(nb, n[v] - weak)
                # (int19) --ceiling: the side that won fewer of the games played never wins more than this part of the
                # game's matches (int18 showed two such sides at 52 and 56 %); the evening-out of Blue and Red below
                # stays inside it, so the two colours may end a few wins apart
                nat = getattr(a, 'played_odds', {}).get(v)
                if a.ceiling and nat and nat[0] != nat[1]:
                    top = int(n[v] * a.ceiling)
                    if nat[0] < nat[1]:
                        hi = max(lo, min(hi, top))
                    else:
                        lo = min(hi, max(lo, n[v] - top))
                plan.append([v, n[v], lo, hi, max(lo, min(hi, n[v] // 2))])
    # Blue's wins: half of every game's matches where its games allow, then one more here and there (the games with
    # the most matches first) until Blue and Red have the same number over the whole cycle.
    total = sum(p[1] for p in plan)
    for sign in (1, -1):
        for p in sorted(plan, key=lambda p: (-p[1], p[0])):
            if (total // 2 - sum(q[4] for q in plan)) * sign <= 0:
                break
            if p[2] <= p[4] + sign <= p[3] and abs(p[4] + sign - p[1] / 2) <= 1:
                p[4] += sign
    for sign in (1, -1):                           # (still off: any game with room)
        for p in sorted(plan, key=lambda p: (-p[1], p[0])):
            while (total // 2 - sum(q[4] for q in plan)) * sign > 0 and p[2] <= p[4] + sign <= p[3]:
                p[4] += sign
    picked = []
    for v, n_v, lo, hi, b in plan:
        for side, k in ((1, b), (2, n_v - b)):
            pool = list(by[v][side])
            rnd.shuffle(pool)
            picked += [pool[i % len(pool)] for i in range(k)]
    return picked, full


def guest_matches(a, out, natural, rnd):
    """--guests "<variant>:<matches>,...": matches of games that one side usually wins (int17), so that a team with no
    even game is on the channel all the same. Shown at about the odds they were played at: of n matches the weaker
    side wins round(n x its part of the games played), never more than it won different games x --uses; nothing is
    picked out beyond that. The same screens as every game (usable()); a game at most --uses times."""
    picked = []
    for item in filter(None, a.guests.split(',')):
        v, n = item.rsplit(':', 1)
        n = int(n)
        if v not in out:
            raise SystemExit('--guests: %s is not among the games left out as one-sided (it is on the table, or has no usable game)' % v)
        weak = 1 if natural[v][0] < natural[v][1] else 2
        k = min(int(round(n * min(natural[v]) / sum(natural[v]))), len(out[v][weak]) * a.uses)
        m = min(n - k, len(out[v][3 - weak]) * a.uses)
        for side, cnt in ((weak, k), (3 - weak, m)):
            pool = list(out[v][side])
            rnd.shuffle(pool)
            picked += [dict(pool[i % len(pool)], guest=True) for i in range(cnt)]
    return picked


def arrange(a, picked, rnd):
    """The order of a cycle: the maps take turns, two matches in a row never have the same two teams, a team plays
    twice in a row as seldom as it can be had, a game's second showing is at least --gap of the cycle from its first.
    -> (order, the count of each thing that could not be had)."""
    n = len(picked)
    gap = int(n * a.gap)
    key = lambda g: (g['variant'], g['seed'])
    best = None
    for attempt in range(a.tries):
        r = random.Random(rnd.random())
        pool = {'stock': [g for g in picked if g['map'] == 'stock'], 'long': [g for g in picked if g['map'] == 'long']}
        left = {}
        for g in picked:
            left[g['variant']] = left.get(g['variant'], 0) + 1
        total = dict(left)
        order, at, bad = [], {}, {'same teams': 0, 'same map': 0, 'a team twice in a row': 0, 'a game again too soon': 0}
        for i in range(n):
            mp = 'stock' if i % 2 == 0 else 'long'
            if not pool[mp]:
                mp = 'long' if mp == 'stock' else 'stock'
            last = order[-1] if order else None

            def cost(g):
                c = r.random()
                # every game spread over the whole cycle: the one most behind its even pace comes first
                c -= 30.0 * (left[g['variant']] / total[g['variant']] - (1 - i / n))
                if key(g) in at and i - at[key(g)] < gap:
                    c += 1000
                if last is not None:
                    c += 2000 * (pair(g) == pair(last)) + 40 * bool(pair(g) & pair(last))
                    c += 1500 * bool(g.get('guest') and last.get('guest'))
                    c += 4 * sum(1 for o in order[-3:] if o['variant'] == g['variant'])
                    c += 2 * sum(1 for o in order[-9:-3] if o['variant'] == g['variant'])
                    c += 3 * sum(1 for o in order[-2:] if pair(o) == pair(g))
                    w = [o['winner'] for o in order[-3:]]
                    c += 3 * (len(w) == 3 and w[0] == w[1] == w[2] == g['winner'])     # no long runs of one colour
                return c
            j = min(range(len(pool[mp])), key=lambda j: cost(pool[mp][j]))
            g = pool[mp].pop(j)
            left[g['variant']] -= 1
            if last is not None:
                bad['same teams'] += pair(g) == pair(last)
                bad['same map'] += g['map'] == last['map']
                bad['a team twice in a row'] += bool(pair(g) & pair(last)) and pair(g) != pair(last)
            bad['a game again too soon'] += key(g) in at and i - at[key(g)] < gap
            at[key(g)] = i
            order.append(g)
        # the cycle repeats: its last match is followed by its first
        bad['same teams'] += pair(order[0]) == pair(order[-1])
        bad['same map'] += order[0]['map'] == order[-1]['map']
        bad['a team twice in a row'] += bool(pair(order[0]) & pair(order[-1])) and pair(order[0]) != pair(order[-1])
        first = {}
        for i, g in enumerate(order):
            first.setdefault(key(g), i)
        bad['a game again too soon'] += sum(1 for k, i in at.items() if first[k] != i and first[k] + n - i < gap)
        score = (bad['same teams'], bad['a game again too soon'], bad['same map'], bad['a team twice in a row'])
        if best is None or score < best[0]:
            best = (score, order, bad)
        if score == (0, 0, 0, 0):
            break
    return improve(a, best[1], random.Random(rnd.random()))


def badness(order, gap):
    """What an order has of the things it should not have (the cycle repeats: the last match is followed by the first)."""
    n = len(order)
    nx = lambda i, k=1: order[(i + k) % n]
    bad = {'same teams': sum(pair(g) == pair(nx(i)) for i, g in enumerate(order)),
           'same map': sum(g['map'] == nx(i)['map'] for i, g in enumerate(order)),
           'a team twice in a row': sum(bool(pair(g) & pair(nx(i))) and pair(g) != pair(nx(i)) for i, g in enumerate(order)),
           'a game again too soon': 0}
    at = {}
    for i, g in enumerate(order):
        at.setdefault((g['variant'], g['seed']), []).append(i)
    for ps in at.values():
        for x in range(len(ps)):
            d = (ps[(x + 1) % len(ps)] - ps[x]) % n
            bad['a game again too soon'] += len(ps) > 1 and 0 < d < gap
    return bad


def improve(a, order, rnd):
    """Swap two matches of the same map wherever that makes the order better, until nothing does: the greedy order
    only ever looked back. -> (order, badness)."""
    order = list(order)
    n = len(order)
    gap = int(n * a.gap)
    key = lambda g: (g['variant'], g['seed'])
    where = {}
    for i, g in enumerate(order):
        where.setdefault(key(g), set()).add(i)

    def term(k):                                   # what the matches k .. k+3 cost together (k is the anchor)
        g, g1, g2, g3 = (order[(k + d) % n] for d in range(4))
        c = 1000 * (pair(g) == pair(g1)) + 300 * (g['map'] == g1['map']) + 40 * bool(pair(g) & pair(g1))
        c += 800 * bool(g.get('guest') and g1.get('guest'))
        c += 3 * (pair(g) == pair(g2)) + 2 * (g['variant'] == g2['variant'])
        return c + (g['winner'] == g1['winner'] == g2['winner'] == g3['winner'])

    def near(i):                                   # a game's other showing too close to position i
        return sum(1000 for j in where[key(order[i])] if j != i and min((i - j) % n, (j - i) % n) < gap)

    def cost(i, j):
        return sum(term(k % n) for k in {(x - d) % n for x in (i, j) for d in range(4)}) + near(i) + near(j)

    def swap(i, j):
        gi, gj = order[i], order[j]
        where[key(gi)].discard(i)
        where[key(gj)].discard(j)
        order[i], order[j] = gj, gi
        where[key(gj)].add(i)
        where[key(gi)].add(j)
    idle = 0
    for step in range(400 * n):
        i = rnd.randrange(n)
        j = rnd.randrange(n)
        if i == j or order[i]['map'] != order[j]['map']:
            continue
        before = cost(i, j)
        swap(i, j)
        if cost(i, j) < before:
            idle = 0
        else:
            swap(i, j)
            idle += 1
            if idle > 60 * n:
                break
    return order, badness(order, gap)


def cmd_table(a):
    games, skipped, played = usable(a)
    # The same game twice (another seed, the same end to the tenth and the same counts) is one match.
    seen, uniq = set(), []
    for g in sorted(games, key=lambda g: (g['variant'], g['seed'])):
        k = (g['variant'], re.sub(r'kod=\S+ ', '', g['line']))
        if k not in seen:
            seen.add(k)
            uniq.append(g)
    by, out = {}, {}
    for g in uniq:
        by.setdefault(g['variant'], {1: [], 2: [], 'map': g['map']})[g['winner']].append(g)
    natural = {}
    for g in games:
        natural.setdefault(g['variant'], [0, 0])[g['winner'] - 1] += 1
    # A game either side can win: both outcomes among its distinct games (--minority of each at least), and the weaker
    # side winning --natural of the games played. The rest are foregone conclusions, or would be all cherry-picking.
    why_out = {}
    for v in sorted(by):
        if min(natural[v]) < a.natural * sum(natural[v]):
            why_out[v] = 'one-sided'
        elif min(len(by[v][1]), len(by[v][2])) < a.minority:
            why_out[v] = 'too few different games won by the weaker side'
    # (int20) A pairing is even only when it is so from both sides: int19 showed Hawk (Blue) v Rush (Red) on the short
    # map as an even game (16:17) while Rush as Blue won 31 of 36. A game whose mirror (the sides changed over) was
    # played and is one-sided is left out with it; --guests may show either at its played odds.
    for v in sorted(by):
        m = mirror(v)
        if v not in why_out and m and m in natural and why_out.get(m) == 'one-sided':
            why_out[v] = 'one-sided the other way round'
    # ... and when, both ways round taken together (on one map), the weaker TEAM wins --pooled of the games played:
    # on the mirrored short map the sides are alike, and Hawk wins 2 of 6 as Blue and 1 of 5 as Red against Rush.
    for v in sorted(by):
        m = mirror(v)
        if v not in why_out and m and m in natural and a.pooled:
            first = natural[v][0] + natural[m][1]          # the wins of v's Blue team, both ways round
            both = sum(natural[v]) + sum(natural[m])
            if min(first, both - first) < a.pooled * both:
                why_out[v] = 'one team wins most games, both ways round'
    for v in sorted(by):
        if v in why_out:
            out[v] = by.pop(v)
    a.played_odds = natural
    # as many matches per map as make the cycle --hours long (or as the games worth showing allow)
    # (int18) the guest matches are chosen first and count in their map's quota and in the cycle's length, so that
    # the maps still take turns and the cycle keeps its --hours (in int17 they came on top)
    guests = guest_matches(a, out, natural, random.Random(a.shuffle + 1)) if a.guests else []
    a.guest_maps = {}
    for g in guests:
        a.guest_maps[g['map']] = a.guest_maps.get(g['map'], 0) + 1
    quota, picked, full = 0, [], True
    while True:
        nxt, ok = select(a, by, quota + 1, random.Random(a.shuffle))
        if not ok:
            full = False
            break
        quota, picked = quota + 1, nxt
        if sum(slot_s(a, g) for g in picked + guests) >= a.hours * 3600:
            break
    rnd = random.Random(a.shuffle)
    order, bad = arrange(a, picked + guests, rnd)
    bad['two guest matches in a row'] = sum(bool(g.get('guest') and order[(i + 1) % len(order)].get('guest')) for i, g in enumerate(order))
    used = sorted({(g['variant'], g['seed']): g for g in order}.values(), key=lambda g: (g['variant'], g['seed']))
    index = {(g['variant'], g['seed']): i for i, g in enumerate(used)}
    secs = sum(slot_s(a, g) for g in order)
    wins = {1: sum(g['winner'] == 1 for g in order), 2: sum(g['winner'] == 2 for g in order)}
    per = {}
    for g in order:
        p = per.setdefault(g['variant'], {'blue': g['blue']['name'], 'red': g['red']['name'], 'map': g['map'], 'matches': 0, 'blue wins': 0})
        if g.get('guest'):
            p['guest'] = True
        p['matches'] += 1
        p['blue wins'] += g['winner'] == 1
    for v, p in per.items():
        p['games'] = len([g for g in used if g['variant'] == v])
        p['played'] = {'blue wins': natural[v][0], 'red wins': natural[v][1]}
    teams = {}
    for g in order:
        for side, t in ((1, g['blue']), (2, g['red'])):
            x = teams.setdefault(t['name'], {'matches': 0, 'wins': 0})
            x['matches'] += 1
            x['wins'] += g['winner'] == side
    pairs = {}
    for g in order:
        names = sorted(pair(g))
        x = pairs.setdefault(' / '.join(names) + (', long map' if g['map'] == 'long' else ', river map'), {'matches': 0, names[0]: 0, names[1]: 0})
        x['matches'] += 1
        x[(g['blue'] if g['winner'] == 1 else g['red'])['name']] += 1
    stats = {
        'played': played, 'usable': len(games), 'skipped': skipped, 'distinct': len(uniq),
        'left out': {v: {'blue wins': natural[v][0], 'red wins': natural[v][1], 'why': why_out[v],
                         'different games': [len(out[v][1]), len(out[v][2])]} for v in sorted(out)},
        'matches': len(order), 'games': len(used), 'hours': round(secs / 3600, 2), 'blue wins': wins[1], 'red wins': wins[2],
        # (int17) the two kinds of match: "even" = a game either side wins, balanced as --share says; "guest" = a game
        # one side usually wins, shown at about its played odds
        'kinds': {'even': {'matches': sum(not g.get('guest') for g in order), 'blue wins': sum(g['winner'] == 1 and not g.get('guest') for g in order)},
                  'guest': {'matches': sum(bool(g.get('guest')) for g in order), 'blue wins': sum(g['winner'] == 1 and bool(g.get('guest')) for g in order)}},
        'not had': bad, 'variants': per, 'teams': teams, 'pairings': pairs,
    }
    doc = {
        'version': 2,
        'name': 'autocolobot live',
        # the first match's intermission starts here; the cycle of matches repeats from it for good
        'epoch': a.epoch,
        'speed': a.speed,        # game-s per real second on air (the duel page's speed)
        'pre': a.pre,            # s before a match: "up next", the pick, the countdown
        'post': a.post,          # s after it: the result on the battlefield
        'tail': a.tail,          # game-s after the referee's line (the engine's own end comes a moment later)
        'pick': a.pick,          # s into a match while a side can still be picked
        'trees': trees(),
        'games': used,
        'order': [index[(g['variant'], g['seed'])] for g in order],
        'stats': stats,
    }
    write(a.json, doc)
    print('%d games played, %d with a usable result (%s), %d distinct' % (played, len(games), ', '.join('%d %s' % (n, k) for k, n in skipped.items()), len(uniq)))
    print('left out, one side wins (nearly) always (Blue:Red of the games played): %s' % ', '.join(
        '%s %d:%d' % (v, natural[v][0], natural[v][1]) for v in sorted(out) if why_out[v] == 'one-sided'))
    print('left out, not even the other way round (its mirror is one-sided, or the weaker team wins under %d %% both ways round): %s' % (round(a.pooled * 100), ', '.join(
        '%s %d:%d' % (v, natural[v][0], natural[v][1]) for v in sorted(out) if why_out[v].endswith('round'))))
    print('left out, the weaker side\'s wins are fewer than %d different games: %s' % (a.minority, ', '.join(
        '%s %d:%d (%d and %d different)' % (v, natural[v][0], natural[v][1], len(out[v][1]), len(out[v][2])) for v in sorted(out) if why_out[v].startswith('too few')) or 'none'))
    report(a, doc)
    if not full:
        print('NOTE: the cycle is shorter than --hours %g: the games worth showing ran out (play more seeds)' % a.hours)
    print('table sha256 %s' % hashlib.sha256(open(a.json, 'rb').read()).hexdigest()[:12])


def write(path, doc):
    """schedule.json: readable, but an order of hundreds of numbers on a few lines."""
    order = doc['order']
    text = json.dumps(dict(doc, order='@ORDER@'), indent=1, sort_keys=True)
    rows = [', '.join(str(i) for i in order[k:k + 30]) for k in range(0, len(order), 30)]
    open(path, 'w').write(text.replace('"@ORDER@"', '[\n  ' + ',\n  '.join(rows) + '\n ]') + '\n')


def report(a, doc):
    """What a table is like, from the table alone."""
    games, order = doc['games'], [doc['games'][i] for i in doc['order']]
    n = len(order)
    secs = sum(doc['pre'] + -(-(g['end'] + doc['tail']) // doc['speed']) + doc['post'] for g in order)
    blue = sum(g['winner'] == 1 for g in order)
    nxt = lambda i: order[(i + 1) % n]
    print('cycle: %d matches of %d games, %.2f h; Blue wins %d, Red %d (%.1f %% / %.1f %%); maps: %d river, %d long; evolved teams in %d; featured-worthy %d; ends %d..%d game-s, median %d' % (
        n, len(games), secs / 3600, blue, n - blue, 100 * blue / n, 100 - 100 * blue / n, sum(g['map'] == 'stock' for g in order),
        sum(g['map'] == 'long' for g in order), sum(g['blue']['evolved'] or g['red']['evolved'] for g in order), sum(g['feature'] for g in order),
        min(g['end'] for g in order), max(g['end'] for g in order), sorted(g['end'] for g in order)[n // 2]))
    print('back to back: the same two teams %d times, the same map %d, one team in both %d (of %d)' % (
        sum(pair(g) == pair(nxt(i)) for i, g in enumerate(order)), sum(g['map'] == nxt(i)['map'] for i, g in enumerate(order)),
        sum(bool(pair(g) & pair(nxt(i))) and pair(g) != pair(nxt(i)) for i, g in enumerate(order)), n))
    per = {}
    for g in order:
        per.setdefault(g['variant'], []).append(g['winner'])
    guest = {g['variant'] for g in games if g.get('guest')}
    worst = min(min(w.count(1), w.count(2)) / len(w) for v, w in per.items() if v not in guest)
    print('the %d games on the table (Blue team, Red team, map: matches, Blue wins; the weakest side of any even game wins %.0f %% of its matches):' % (len(per), 100 * worst))
    for v in sorted(per):
        g = next(g for g in games if g['variant'] == v)
        print('  %-16s %-8s vs %-8s %-5s %3d matches, Blue wins %3d (%2.0f %%)%s' % (v, g['blue']['name'], g['red']['name'], 'long' if g['map'] == 'long' else 'river',
                                                                                   len(per[v]), per[v].count(1), 100 * per[v].count(1) / len(per[v]),
                                                                                   '  guest: one side usually wins, shown at its played odds' if v in guest else ''))
    if guest:
        ng = sum(bool(g.get('guest')) for g in order)
        print('guest matches: %d of %d; two in a row %d times' % (ng, n, sum(bool(g.get('guest') and nxt(i).get('guest')) for i, g in enumerate(order))))
    teams = {}
    for g in order:
        for side, t in ((1, g['blue']), (2, g['red'])):
            x = teams.setdefault(t['name'], [0, 0])
            x[0] += 1
            x[1] += g['winner'] == side
    print('teams (matches, won): ' + ', '.join('%s %d, %.0f %%' % (t, x[0], 100 * x[1] / x[0]) for t, x in sorted(teams.items())))
    uses = {}
    for i in doc['order']:
        uses[i] = uses.get(i, 0) + 1
    print('a game is shown %s' % ', '.join('%d time%s: %d games' % (k, '' if k == 1 else 's', sum(1 for u in uses.values() if u == k)) for k in sorted(set(uses.values()))))


def cmd_replay(a):
    """Play the table's games again on this checkout and say whether the table still holds."""
    doc = json.load(open(a.json))
    if doc.get('version') != 2:
        sys.exit('make_schedule.py replay: %s is not a version 2 table' % a.json)
    t = trees()
    games = doc['games']
    if a.n:
        games = random.Random(7).sample(games, min(a.n, len(games)))
    d = logdir(a, t)
    if not batch(d, [(g['variant'], g['seed']) for g in games], a.jobs, 'replayed'):
        print('replay: NOT FINISHED (stopped): run the same command again, the games played so far are kept in %s' % d)
        sys.exit(3)
    changed, lost = [], []
    for g in games:
        f = facts(os.path.join(d, '%s-%d.log' % (g['variant'], g['seed'])))
        if f['line'] == g['line'] and abs(f['end'] - g['end']) < 1e-3:
            continue
        changed.append((g, f))
        if f['line'] is None or f['winner'] not in (1, 2) or f['errors'] or not a.min <= f['end'] <= a.max:
            lost.append(g)
    order = [doc['games'][i] for i in doc['order']]
    what = 'all %d games of the table' % len(games) if not a.n else '%d of the table\'s %d games (a sample)' % (len(games), len(doc['games']))
    same_trees = doc.get('trees') == t
    if not changed:
        print('replay: identical: %s end as recorded (%d matches a cycle)' % (what, len(order)))
        if not same_trees and not a.n and not a.dry:
            doc['trees'] = t
            write(a.json, doc)
            print('replay: %s now records this checkout\'s trees (codebattle %s, engine %s); nothing else in it changed' % (
                os.path.basename(a.json), t['codebattle'][:8], t['engine'][:8]))
        return
    turned = [g for g, f in changed if f['winner'] != g['winner']]
    hit = sum(1 for g in order if any(g is c for c, _ in changed))
    print('replay: %d changed, of %s (%d with another winner, %d no longer usable); %d of the cycle\'s %d matches show one of them' % (
        len(changed), what, len(turned), len(lost), hit, len(order)))
    for g, f in changed:
        print('  %s seed %d: %s at %.1f game-s -> %s' % (g['variant'], g['seed'], 'Blue' if g['winner'] == 1 else 'Red', g['end'],
                                                       'no usable result' if g in lost else '%s at %.1f game-s' % ('Blue' if f['winner'] == 1 else 'Red', f['end'])))
    if a.update and not a.n and not lost:
        for g, f in changed:
            g.update(entry(g['variant'], g['seed'], f))
        doc['trees'] = t
        doc.pop('stats', None)
        write(a.json, doc)
        print('replay: --update: the table now has the new results, in the old order (its matches start at other times from the first changed one on):')
        report(a, doc)
        return
    print('replay: the table is as it was. --update takes the new results in the old order%s; "play" and "table" pick the matches anew.' % (
        ' (not possible here: a game without a usable result has to be replaced)' if lost else ''))
    sys.exit(1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['play', 'table', 'replay', 'report'])
    ap.add_argument('--out', help='the logs\' root: one dir per pair of trees (codebattle, engine) under it')
    ap.add_argument('--json', default=os.path.join(HERE, 'schedule.json'))
    ap.add_argument('--seeds', default='2101-2112')
    ap.add_argument('--jobs', type=int, default=3)
    ap.add_argument('--variants', default='', help='play / table: only the games whose name matches this regular expression')
    ap.add_argument('--hours', type=float, default=25, help='table: the length of the cycle')
    ap.add_argument('--minority', type=int, default=3, help='table: a game is shown only if each side wins at least this many distinct games of it')
    ap.add_argument('--natural', type=float, default=0.15, help='table: ... and wins at least this part of the games played')
    ap.add_argument('--pooled', type=float, default=0.3, help='table: ... and, with the same game the other way round, the weaker team wins at least this part of the games played (0 = not asked)')
    ap.add_argument('--share', type=float, default=0.4, help='table: the least part of a game\'s matches its weaker side wins')
    ap.add_argument('--close', type=float, default=0.0, help='table: closer games get more of the slots: a game\'s weight is (2 x its weaker side\'s part of the games played) to this power (0 = all games alike)')
    ap.add_argument('--ceiling', type=float, default=0.5, help='table: the most of a game\'s matches that the side which won fewer of the games played may win (0 = no ceiling, as int18)')
    ap.add_argument('--guests', default='', help='table: "<variant>:<matches>,...": matches of games one side usually wins, at their played odds')
    ap.add_argument('--uses', type=int, default=2, help='table: how often one game may be shown in a cycle')
    ap.add_argument('--gap', type=float, default=0.3, help='table: a game\'s second showing is at least this part of the cycle after its first')
    ap.add_argument('--tries', type=int, default=40, help='table: orders tried')
    ap.add_argument('--update', action='store_true', help='replay: write the changed results into the table (the order stays)')
    ap.add_argument('--dry', action='store_true', help='replay: never write the table')
    ap.add_argument('--min', type=float, default=70, help='shortest match kept, game-s')
    ap.add_argument('--max', type=float, default=540, help='longest match kept, game-s')
    ap.add_argument('--shuffle', type=int, default=17)
    ap.add_argument('--epoch', default='2026-12-23T00:00:00Z')
    ap.add_argument('--speed', type=float, default=2)
    ap.add_argument('--pre', type=int, default=30)
    ap.add_argument('--post', type=int, default=20)
    ap.add_argument('--tail', type=float, default=4)
    ap.add_argument('--pick', type=int, default=30)
    ap.add_argument('--n', type=int, default=0, help='replay: only a sample of this many games')
    a = ap.parse_args()
    if a.cmd != 'report' and not a.out:
        ap.error('--out is needed')
    {'play': cmd_play, 'table': cmd_table, 'replay': cmd_replay, 'report': lambda a: report(a, json.load(open(a.json)))}[a.cmd](a)


if __name__ == '__main__':
    main()
