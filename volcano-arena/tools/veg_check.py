#!/usr/bin/env python3
"""Independent check of a vegetation block against the saves it will be appended to.
usage: veg_check.py <veg.sav> <data.sav>...   exit 1 on any violation."""
import math
import re
import sys

sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
import veg_generate as G  # noqa: E402

veg, saves = sys.argv[1], sys.argv[2:]
t = G.Terrain(G.HEIGHTMAP)
ids, objs = G.read_saves(saves)
bad, n, safe = [], 0, 'palette safe' in open(veg).readline()
visits = __import__("os").path.join(G.HERE, '..', 'vegetation', 'visit_grid.txt')
z = G.Zones(t, objs, visits if safe else None, 'safe' if safe else 'full')
seen = set()
for k, line in enumerate(open(veg, encoding='latin-1'), 1):
    if not line.startswith('CreateObject '):
        continue
    n += 1
    m = re.match(r'CreateObject type=(\w+) id=(\d+) pos=([-\d.]+);([-\d.]+);([-\d.]+) angle=0;([-\d.]+);0 zoom=', line)
    if not m:
        bad.append((k, 'format')); continue
    name, i, x, y, zz = m.group(1), int(m.group(2)), float(m.group(3)), float(m.group(4)), float(m.group(5))
    cls = G.TYPES[name][0]
    h = t.h(x, zz)
    if i in ids or i in seen: bad.append((k, 'duplicate id %d' % i))
    seen.add(i)
    if not (h - 1.7 <= y <= h - 0.1): bad.append((k, 'y %.2f vs terrain %.2f (float or buried)' % (y, h)))
    if h < G.WATER + G.DRY[cls] - 0.05: bad.append((k, 'wet (terrain %.1f)' % h))
    if t.slope(x, zz) > G.SLOPE_MAX[cls] + 1e-6: bad.append((k, 'slope %.2f' % t.slope(x, zz)))
    if not z.allowed(cls, x, zz) and not (' clip=0' in line): bad.append((k, '%s (%s) in a forbidden zone' % (name, cls)))
    if name in ('Mushroom2', 'Tree4', 'Tree5'): bad.append((k, 'excluded type %s' % name))
print('%s: %d plants, %d problems' % (veg, n, len(bad)))
for b in bad[:20]:
    print('  line %d: %s' % b)
sys.exit(1 if bad else 0)
