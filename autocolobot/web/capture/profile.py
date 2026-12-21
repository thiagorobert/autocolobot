#!/usr/bin/env python3
"""Read a Chrome CPU profile (capture.mjs --cpu-profile) of the web build.

  profile.py run.cpuprofile [--hitch MS] [--top N]

Prints where the page's main thread spent its time: self time per function and time under a few engine entry points
(needs a build with the function names: ACWEB_PROFILING=1 at configure time). --hitch MS also lists every stretch of
MS or more without an idle sample (a slow frame) with what ran in it.
"""
import collections
import json
import re
import sys

args = sys.argv[1:]
path = args[0]
hitch = float(args[args.index('--hitch') + 1]) if '--hitch' in args else 0.0
top = int(args[args.index('--top') + 1]) if '--top' in args else 25
p = json.load(open(path))
nodes = {n['id']: n for n in p['nodes']}
parent = {}
for n in p['nodes']:
    for c in n.get('children', []):
        parent[c] = n['id']


def name(i):
    f = nodes[i]['callFrame']
    n = f['functionName'] or '(anonymous)'
    n = re.sub(r'\(.*', '', n) if not n.startswith('(') else n     # C++ arguments off
    return n[:70]


stacks = {}


def stack(i):
    if i not in stacks:
        s, k = [], i
        while k in nodes:
            s.append(name(k))
            k = parent.get(k)
        stacks[i] = s      # leaf first
    return stacks[i]


IDLE = {'(idle)', '(program)', '(root)'}
samples, deltas = p['samples'], p['timeDeltas']
self_t, incl_t = collections.Counter(), collections.Counter()
busy = 0.0
runs, cur = [], None
for i, d in zip(samples, deltas):
    ms = d / 1000.0
    st = stack(i)
    if st[0] in ('(idle)', '(program)'):
        if cur and cur['ms'] >= hitch > 0:
            runs.append(cur)
        cur = None
        continue
    busy += ms
    self_t[st[0]] += ms
    for n in set(st):
        incl_t[n] += ms
    if hitch > 0:
        if cur is None:
            cur = {'ms': 0.0, 'self': collections.Counter(), 'incl': collections.Counter()}
        cur['ms'] += ms
        cur['self'][st[0]] += ms
        for n in set(st):
            cur['incl'][n] += ms
total = sum(deltas) / 1000.0
print('%s: %.1f s, main thread busy %.1f s (%.0f %%)' % (path, total / 1000, busy / 1000, 100 * busy / max(total, 1)))
print('\nself time (ms, %% of busy):')
for n, t in self_t.most_common(top):
    print('  %8.0f %5.1f%%  %s' % (t, 100 * t / busy, n))
print('\ntime under (ms, %% of busy):')
for n, t in incl_t.most_common(top * 2):
    if n not in IDLE:
        print('  %8.0f %5.1f%%  %s' % (t, 100 * t / busy, n))
if hitch > 0:
    print('\nstretches of %.0f ms or more without an idle sample: %d' % (hitch, len(runs)))
    for r in runs:
        print('  %.0f ms: self %s' % (r['ms'], ', '.join('%s %.0f' % (n[:40], t) for n, t in r['self'].most_common(4))))
        under = [(n, t) for n, t in r['incl'].most_common(60) if '::' in n and r['ms'] * 0.12 < t < r['ms'] * 0.9]
        print('         under %s' % ', '.join('%s %.0f' % (n[:48], t) for n, t in under[:9]))
