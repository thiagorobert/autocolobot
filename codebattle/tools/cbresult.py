#!/usr/bin/env python3
"""Score code-battle logs (colobot stderr captured by run_cb.sh).

The referee (ai/cb_referee.txt) writes one line per game:
  [INFO]: time: <gt>, msg: CBRESULT winner=<1|2|0> reason=<wipe|ko|timeout> t=<game s> T1 ... | T2 ... score1= score2=
and each base program writes "CBTEAM team=<n> side=<A|B> strategy=..." at its start, so a game's winner
is mapped to a STRATEGY (A or B) whichever side it played. Fallbacks, in order: "YOU WIN" = team 1 won,
"YOU LOSE" = team 2 won (the scene's backup EndMissionTake; only if the referee did not report); else
no result (TIMEDOUT / crash / closed window). Only "time: ..., msg:" lines are read (message() is also
echoed by the display-text logger without the time).

usage: cbresult.py [--tsv] <log>...
"""
import re
import statistics
import sys

MSG = re.compile(r'time: ([0-9.]+), msg: (CB[A-Z]+)\b ?(.*)')


def kv(s):
    return dict(re.findall(r'(\w+)=([^\s|]+)', s))


def parse(path):
    g = {'file': path, 'side': {}, 'winner': None, 'reason': None, 't': None, 'units': {1: 0, 2: 0},
         'lost': {1: 0, 2: 0}, 'serr': 0, 'serr_txt': [], 'real': None, 'conc': False, 'end': '',
         'fps': [], 'stat': None, 'research': {}}
    with open(path, errors='replace') as f:
        for line in f:
            m = MSG.search(line)
            if m:
                tag, rest = m.group(2), m.group(3)
                d = kv(rest)
                if tag == 'CBTEAM':
                    g['side'][int(d['team'])] = d.get('side', '?')
                    g['research'][int(d['team'])] = 'sh%s tr%s wi%s' % (d.get('shooter', '?'), d.get('tracked', '?'), d.get('winged', '?'))
                elif tag == 'CBUNIT':
                    g['units'][int(d.get('team', 0)) or 0] = g['units'].get(int(d.get('team', 0)), 0) + 1
                elif tag == 'CBLOST':
                    g['lost'][int(d['team'])] = g['lost'].get(int(d['team']), 0) + 1
                elif tag == 'CBRESULT':
                    g['winner'] = int(d['winner'])
                    g['reason'] = d['reason']
                    g['t'] = float(d['t'])
                    g['stat'] = rest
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
            elif 'ACSTATUS' in line:
                mm = re.search(r'fps=([0-9.]+)', line)
                if mm and float(mm.group(1)) > 0:
                    g['fps'].append(float(mm.group(1)))
    w = g['winner']
    if w is None:
        g['wside'] = '-'
    elif w == 0:
        g['wside'] = 'draw'
    else:
        g['wside'] = g['side'].get(w, '?')
    return g


def main(argv):
    tsv = False
    if argv[:1] == ['--tsv']:
        tsv, argv = True, argv[1:]
    games = [parse(p) for p in argv]
    cols = ['game', 'T1', 'T2', 'winner', 'reason', 'game_s', 'real_s', 'units1', 'units2', 'lost1', 'lost2',
            'serr', 'fps', 'conc', 'research']
    rows = []
    for g in games:
        rows.append([g['file'].split('/')[-1], g['side'].get(1, '?'), g['side'].get(2, '?'),
                     g['wside'], g['reason'] or (g['end'] or '?'),
                     '%.0f' % g['t'] if g['t'] is not None else '-',
                     '%.0f' % g['real'] if g['real'] is not None else '-',
                     g['units'].get(1, 0), g['units'].get(2, 0), g['lost'].get(1, 0), g['lost'].get(2, 0),
                     g['serr'], '%.0f' % statistics.median(g['fps']) if g['fps'] else '-',
                     '!' if g['conc'] else '', ' / '.join(g['research'].get(t, '?') for t in (1, 2))])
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
        for s in ('A', 'B'):
            on1 = [g for g in valid if g['side'].get(1) == s]
            if on1:
                print('  %s as team 1 (Blue, south): %d games, %s won %d' % (s, len(on1), s, sum(1 for g in on1 if g['wside'] == s)))


if __name__ == '__main__':
    main(sys.argv[1:])
