#!/usr/bin/env python3
"""Score code-battle logs (colobot stderr captured by run_cb.sh).

The referee (ai/cb_referee.txt) writes one line per game:
  [INFO]: time: <gt>, msg: CBRESULT winner=<1|2|0> reason=<wipe|ko|timeout> t=<game s> T1 ... | T2 ... score1= score2=
and each base program writes "CBTEAM team=<n> side=<A|B|C> strategy=..." at its start, so a game's winner
is mapped to a STRATEGY (A = Blitz, B = Hawk, C = Thieves) whichever side it played. The T1/T2/winner columns
show the strategy LETTER; (12-12) the "won" column and the summary name the winning strategy in words. Fallbacks, in order: "YOU WIN" = team 1 won,
"YOU LOSE" = team 2 won (the scene's backup EndMissionTake; only if the referee did not report); else
no result (TIMEDOUT / crash / closed window). Only "time: ..., msg:" lines are read (message() is also
echoed by the display-text logger without the time).

reason (12-09 rule (a)): wipe | ko (the loser had no powered unit) | ko-energy (it still had armed units with a cell
too weak to fire, < 0.10) | ko-eco (only grabbers with a cell, but no Converter: no Titanium ever again) | timeout.

Factory columns (12-09, from the engine's ACFACT lines and the referee's CBLOST/CBRESULT):
  built1/2  units the team's BotFactory completed (ACFACT done; the referee's built= if no ACFACT lines)
  blk1/2    game-s the factory was blocked: from a failed start (370 no Titanium within 2 m of the centre,
            371 a vehicle within 2.5 m) to the next successful start, or to the end of the game
  err1/2    failed factory starts (each factory() call that failed)
  fdead1/2  the team's units lost within 8 m of their own BotFactory (CBLOST dfac=)
  wf1/2     wrecks within 8 m of the team's BotFactory at the end (referee wf=)

usage: cbresult.py [--tsv] <log>...
"""
import re
import statistics
import sys

MSG = re.compile(r'time: ([0-9.]+), msg: (CB[A-Z]+)\b ?(.*)')


def kv(s):
    return dict(re.findall(r'(\w+)=([^\s|]+)', s))


def parse(path):
    g = {'file': path, 'side': {}, 'strat': {}, 'winner': None, 'reason': None, 't': None, 'units': {1: 0, 2: 0},
         'lost': {1: 0, 2: 0}, 'serr': 0, 'serr_txt': [], 'real': None, 'conc': False, 'end': '',
         'fps': [], 'stat': None, 'research': {}, 'built': {1: 0, 2: 0}, 'rbuilt': {}, 'blk': {1: 0.0, 2: 0.0},
         'blk0': {}, 'err': {1: 0, 2: 0}, 'fdead': {1: 0, 2: 0}, 'wf': {}, 'acfact': False, 'tlast': 0.0}
    with open(path, errors='replace') as f:
        for line in f:
            m = MSG.search(line)
            if m:
                tag, rest = m.group(2), m.group(3)
                d = kv(rest)
                if tag == 'CBTEAM':
                    g['side'][int(d['team'])] = d.get('side', '?')
                    g['strat'][int(d['team'])] = d.get('strategy', '?').capitalize()
                    g['research'][int(d['team'])] = 'sh%s tr%s wi%s' % (d.get('shooter', '?'), d.get('tracked', '?'), d.get('winged', '?'))
                elif tag == 'CBUNIT':
                    g['units'][int(d.get('team', 0)) or 0] = g['units'].get(int(d.get('team', 0)), 0) + 1
                elif tag == 'CBLOST':
                    g['lost'][int(d['team'])] = g['lost'].get(int(d['team']), 0) + 1
                    df = float(d.get('dfac', '-1'))
                    if 0 <= df < 8:
                        g['fdead'][int(d['team'])] += 1
                elif tag == 'CBRESULT':
                    g['winner'] = int(d['winner'])
                    g['reason'] = d['reason']
                    g['t'] = float(d['t'])
                    g['stat'] = rest
                    for team, part in zip((1, 2), rest.split('|')[:2]):
                        mm = re.search(r'built=(\d+) wf=(\d+)', part)
                        if mm:
                            g['rbuilt'][team], g['wf'][team] = int(mm.group(1)), int(mm.group(2))
                elif tag == 'CBSTAT':
                    g['stat'] = rest
                continue
            if 'autocolobot: script error' in line:
                g['serr'] += 1
                if len(g['serr_txt']) < 3:
                    g['serr_txt'].append(line.strip()[:160])
            elif 'YOU WIN' in line and g['winner'] is None:
                g['winner'], g['reason'] = 1, 'endtake'
            elif 'YOU LOSE' in line and g['winner'] is None:
                g['winner'], g['reason'] = 2, 'endtake'
            elif line.startswith('DONE:') or line.startswith('TIMEDOUT:'):
                g['end'] = line.split(':')[0]
                g['real'] = float(line.split()[1])
            elif line.startswith('CONCURRENT:'):
                g['conc'] = True
            elif 'ACFACT t=' in line:
                mm = re.search(r'ACFACT t=([0-9.]+) fac=\d+ team=(\d+) (start|err|done)', line)
                if mm:
                    t, team, what = float(mm.group(1)), int(mm.group(2)), mm.group(3)
                    g['acfact'] = True
                    if what == 'done':
                        g['built'][team] = g['built'].get(team, 0) + 1
                    elif what == 'err':
                        g['err'][team] = g['err'].get(team, 0) + 1
                        g['blk0'].setdefault(team, t)
                    elif what == 'start' and team in g['blk0']:
                        g['blk'][team] = g['blk'].get(team, 0.0) + t - g['blk0'].pop(team)
            elif 'ACSTATUS' in line:
                mm = re.search(r'ACSTATUS t=([0-9.]+)', line)
                if mm:
                    g['tlast'] = float(mm.group(1))
                mm = re.search(r'fps=([0-9.]+)', line)
                if mm and float(mm.group(1)) > 0:
                    g['fps'].append(float(mm.group(1)))
    tend = g['t'] if g['t'] is not None else g['tlast']
    for team, t0 in g['blk0'].items():       # still blocked at the end
        g['blk'][team] = g['blk'].get(team, 0.0) + max(0.0, tend - t0)
    if not g['acfact']:
        g['built'] = dict(g['rbuilt']) if g['rbuilt'] else {1: None, 2: None}
    w = g['winner']
    if w is None:
        g['wside'] = '-'
    elif w == 0:
        g['wside'] = 'draw'
    else:
        g['wside'] = g['side'].get(w, '?')
    g['won'] = {'-': '-', 'draw': 'draw'}.get(g['wside'], g['strat'].get(w, '?'))
    return g


def main(argv):
    tsv = False
    if argv[:1] == ['--tsv']:
        tsv, argv = True, argv[1:]
    games = [parse(p) for p in argv]
    cols = ['game', 'T1', 'T2', 'winner', 'reason', 'game_s', 'real_s', 'units1', 'units2', 'lost1', 'lost2',
            'built1', 'built2', 'blk1', 'blk2', 'err1', 'err2', 'fdead1', 'fdead2', 'wf1', 'wf2',
            'serr', 'fps', 'conc', 'research', 'won']

    def opt(v, fmt='%s'):
        return '-' if v is None else fmt % v
    rows = []
    for g in games:
        rows.append([g['file'].split('/')[-1], g['side'].get(1, '?'), g['side'].get(2, '?'),
                     g['wside'], g['reason'] or (g['end'] or '?'),
                     '%.0f' % g['t'] if g['t'] is not None else '-',
                     '%.0f' % g['real'] if g['real'] is not None else '-',
                     g['units'].get(1, 0), g['units'].get(2, 0), g['lost'].get(1, 0), g['lost'].get(2, 0),
                     opt(g['built'].get(1)), opt(g['built'].get(2)),
                     opt(g['blk'].get(1) if g['acfact'] else None, '%.0f'), opt(g['blk'].get(2) if g['acfact'] else None, '%.0f'),
                     opt(g['err'].get(1) if g['acfact'] else None), opt(g['err'].get(2) if g['acfact'] else None),
                     g['fdead'][1], g['fdead'][2], opt(g['wf'].get(1)), opt(g['wf'].get(2)),
                     g['serr'], '%.0f' % statistics.median(g['fps']) if g['fps'] else '-',
                     '!' if g['conc'] else '', ' / '.join(g['research'].get(t, '?') for t in (1, 2)), g['won']])
    sep = '\t' if tsv else '  '
    print(sep.join(cols))
    for r in rows:
        print(sep.join(str(x) for x in r))
    for g in games:
        for t in g['serr_txt']:
            print('  script error in %s: %s' % (g['file'].split('/')[-1], t))
    valid = [g for g in games if not g['conc']]
    if len(games) > 1:
        a = sum(1 for g in valid if g['wside'] == 'A')
        b = sum(1 for g in valid if g['wside'] == 'B')
        d = sum(1 for g in valid if g['wside'] == 'draw')
        n = sum(1 for g in valid if g['wside'] == '-' or g['wside'] == '?')
        print('N=%d (excluding %d concurrent): A wins %d, B wins %d, draws %d, no result %d'
              % (len(valid), len(games) - len(valid), a, b, d, n))
        reasons = {}
        for g in valid:
            reasons[g['reason'] or '-'] = reasons.get(g['reason'] or '-', 0) + 1
        print('  reasons: ' + ', '.join('%s %d' % kv for kv in sorted(reasons.items())))
        for s in ('A', 'B'):
            on1 = [g for g in valid if g['side'].get(1) == s]
            if on1:
                print('  %s as team 1 (Blue, south): %d games, %s won %d' % (s, len(on1), s, sum(1 for g in on1 if g['wside'] == s)))
        # (12-12) by name, any pairing: wins per strategy, and per strategy as team 1 (south) / team 2 (north)
        names = sorted({n for g in valid for n in g['strat'].values()})
        print('  by name: ' + ', '.join('%s %d' % (n, sum(1 for g in valid if g['won'] == n)) for n in names)
              + ', draws %d, no result %d' % (d, n))
        for nm in names:
            for t, where in ((1, 'south'), (2, 'north')):
                on = [g for g in valid if g['strat'].get(t) == nm]
                if on:
                    print('  %s as team %d (%s): %d games, won %d' % (nm, t, where, len(on), sum(1 for g in on if g['won'] == nm)))


if __name__ == '__main__':
    main(sys.argv[1:])
