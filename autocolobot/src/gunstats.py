#!/usr/bin/env python3
"""Gun accuracy per game from the engine's ACGUN lines (Autocolobot log-only mod, 2026-12-07).

    ACGUN t=<gt> <id>:fired,ant,antKill,queen,bot,other,ground,expired ...

Counters are cumulative PARTIGUN1 particles per shooter id (3 particles per 0.05 s of fire()).
The last ACGUN line of a log (also written just before YOU WIN / YOU LOSE) is the total.
Shooter ids: 150-155 and 300 in the volcano saves (tanks or flyers, per variant).

Per game it prints, over all shooters (and with -v per shooter):
  fired     particles fired
  hit%      (ant + queen hits) / fired      -- useful hits
  ant% q%   ant hits / fired, queen hits / fired
  ff%       hits on own bots (friendly fire) / fired
  gnd%      particles that hit the terrain / fired (shot too low / blocked)
  exp%      particles that flew their full 2 s (100 CBOT) without hitting anything (too high / wide)
  kills     ant kills credited to the gun (hit that turned the ant to dying)
  p/kill    particles fired per ant kill

Usage: python3 gunstats.py [-v] [--tsv] <log> [<log> ...]
"""
import os
import re
import sys

RE = re.compile(r'ACGUN t=([\d.]+)((?: -?\d+:[\d,]+)+)')
F = ['fired', 'ant', 'kill', 'queen', 'bot', 'other', 'ground', 'expired']


def last_counts(path):
    last = None
    with open(path, errors='replace') as f:
        for line in f:
            m = RE.search(line)
            if m:
                last = m.group(2)
    out = {}
    if last:
        for tok in last.split():
            sid, vals = tok.split(':')
            out[int(sid)] = dict(zip(F, map(int, vals.split(','))))
    return out


def row(name, c):
    f = max(1, c['fired'])
    pct = lambda x: '%.1f' % (100.0 * x / f)
    return [name, str(c['fired']), pct(c['ant'] + c['queen']), pct(c['ant']), pct(c['queen']),
            pct(c['bot']), pct(c['ground']), pct(c['expired']), str(c['kill']),
            ('%.0f' % (c['fired'] / c['kill'])) if c['kill'] else '-']


def main(argv):
    verbose = '-v' in argv
    tsv = '--tsv' in argv
    files = [a for a in argv if not a.startswith('-')]
    if not files:
        print(__doc__)
        return 2
    cols = ['game/shooter', 'fired', 'hit%', 'ant%', 'q%', 'ff%', 'gnd%', 'exp%', 'kills', 'p/kill']
    rows = []
    tot = dict.fromkeys(F, 0)
    for p in files:
        per = last_counts(p)
        g = dict.fromkeys(F, 0)
        for sid, c in sorted(per.items()):
            for k in F:
                g[k] += c[k]
                tot[k] += c[k]
            if verbose:
                rows.append(row('  %d' % sid, c))
        rows.append(row(os.path.basename(p), g))
    if len(files) > 1:
        rows.append(row('ALL', tot))
    if tsv:
        print('\t'.join(cols))
        for r in rows:
            print('\t'.join(r))
        return 0
    w = [max(len(c), *(len(r[i]) for r in rows)) for i, c in enumerate(cols)]
    print('  '.join(c.ljust(w[i]) for i, c in enumerate(cols)))
    for r in rows:
        print('  '.join(v.ljust(w[i]) for i, v in enumerate(r)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
