#!/usr/bin/env python3
"""The live table's screen for robots that look stuck (int17).

  COLOBOT_UNITTRACE=1 make_schedule.py play --out <dir> ...     # the candidate games with the unit trace in their logs
  stuck_screen.py <log dir> [--seconds 10] [--jobs 3]           # writes <log dir>/stuck.txt
  make_schedule.py table --out <dir> ...                        # leaves the listed games out ("stuck robot")

A game is listed when codebattle/tools/dumb.py finds in it a "stuck and aimless" episode (push, repeat, dither, beside,
trail) of --seconds or more. Only logs with a trace are read; a game without one is never listed, so say how many had
one (the last line). The unit trace does not change a game (checked in int17: the referee's lines of 233 games played
with and without it are equal).
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DUMB = os.path.join(HERE, '..', '..', '..', 'codebattle', 'tools', 'dumb.py')


def main():
    a = sys.argv[1:]
    opt = lambda k, d: a[a.index(k) + 1] if k in a else d
    d, least, jobs = a[0], float(opt('--seconds', '10')), opt('--jobs', '3')
    traced = []
    for n in sorted(os.listdir(d)):
        if n.endswith('.log'):
            with open(os.path.join(d, n), errors='replace') as f:
                if 'ACTR ' in f.read(4000000):
                    traced.append(os.path.join(d, n))
    stuck = {}
    for i in range(0, len(traced), 200):
        out = subprocess.run([sys.executable, DUMB] + traced[i:i + 200] + ['--list', '--jobs', jobs], check=True,
                             capture_output=True, text=True).stdout
        for l in out.split('\n'):
            m = re.match(r'(\S+) t=([\d.]+) \+([\d.]+) id=\d+ at \(\S+\) (push|repeat|dither|beside|trail) \|', l)
            if m and float(m.group(3)) >= least:
                stuck.setdefault(m.group(1), []).append('%s t=%s +%s' % (m.group(4), m.group(2), m.group(3)))
    with open(os.path.join(d, 'stuck.txt'), 'w') as f:
        f.write(''.join(g + '\n' for g in sorted(stuck)))
    with open(os.path.join(d, 'stuck-why.txt'), 'w') as f:
        f.write(''.join('%s: %s\n' % (g, '; '.join(stuck[g])) for g in sorted(stuck)))
    print('%d games with a trace, %d with a stuck episode of %g s or more (stuck.txt, stuck-why.txt)' % (len(traced), len(stuck), least))


if __name__ == '__main__':
    main()
