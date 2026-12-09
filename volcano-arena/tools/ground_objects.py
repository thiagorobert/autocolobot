#!/usr/bin/env python3
"""Put the volcano saves' fixed objects on the ground (and move the base next to the tank start).

Why: the hand-made volcano saves write every object at pos=X;200;Z. On load, CRobotMain::IOReadObject
sets each object to its saved position. Units (tanks, flyers, queens, ants, the astronaut) have physics
and are on the terrain from the first frame (in-game probe, 2026-12-08: (position.z + 8) - topo-height
= 0.0 for tanks, +0.6 ants, +1.5 queens, +0.9 astronaut: model origins). Objects without physics keep
y = 200: the SpaceShip floated 138 m above its pad, the PowerStation 172 m, the RepairCenter 147 m, and
the v5c AlienNests likewise. This tool writes their y as the terrain height at their x/z.

Terrain height (CBOT m) = (255 - pixel) / 4 of textures/relief_volcano_big.png, 5 CBOT m per pixel,
centred, image rows running from +y (north) down. Bilinear. Checked against the in-game probe
(topo() + 8, the scene's water level): exact on the probe grid away from building pads.

Moves (the base was laid out under floating buildings; on the ground some spots are poor):
  SpaceShip    650,-650 -> 660,-660   flattest dry spot next to the tanks (1.7 m relief over r=15 vs 3.3 m),
                                     30 m behind tank 152, away from the queens
  Me           670,-650 -> 685,-650   off the ship's 18-m pad; beside the ship
  PowerStation 630,-580 -> 690,-625   was on a 7-m slope IN FRONT of the tanks (in their path to the
                                     queens); now flat (0.7 m over r=6), beside the ship, behind the tanks
  RepairCenter 700,-580 (kept)        flat (1.4 m over r=6), east of the tanks, off their path
Everything else keeps its x/z. Units keep y=200 (the engine grounds them; see above).

usage: ground_objects.py [--check] <data.sav>...   (rewrites in place unless --check)
"""

import math
import os
import re
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
HEIGHTMAP = os.path.join(HERE, '..', 'textures', 'relief_volcano_big.png')
WATER = 8.0          # scene TerrainWater level (CBOT m)
DRY_MARGIN = 2.0     # a fixed object must stand at least this far above the water

# Fixed objects (no physics): their saved y is where they stay.
FIXED = {'SpaceShip', 'PowerStation', 'RepairCenter', 'AlienNest', 'Factory', 'Research', 'Radar',
         'ConvertStation', 'PowerPlant', 'Derrick', 'Station', 'Repair', 'Destroyer', 'NuclearPlant',
         'AutoLab', 'ExchangePost', 'LargeStore', 'PowerCaptor', 'DefenseTower', 'TitaniumOre',
         'UraniumOre', 'KeyA', 'KeyB', 'KeyC', 'KeyD', 'Titanium', 'PowerCell', 'NuclearCell'}
# Footprint radius (CBOT m) for the clearance check; the SpaceShip's building pad is 18.4 m
# (AddBuildingLevel 73.4 world / 4).
RADIUS = {'SpaceShip': 18.4, 'PowerStation': 6.0, 'RepairCenter': 6.0, 'AlienNest': 4.0, 'Me': 2.0}
MOVES = {
    ('SpaceShip', 650, -650): (660, -660),
    ('Me', 670, -650): (685, -650),
    ('PowerStation', 630, -580): (690, -625),
}

_im = Image.open(HEIGHTMAP)
_W, _H = _im.size
_px = _im.load()


def terrain(x, y):
    fx = (x + 1600) / 5.0
    fy = _H - 1 - (y + 1600) / 5.0
    i, j = int(math.floor(fx)), int(math.floor(fy))
    u, v = fx - i, fy - j

    def g(a, b):
        return _px[min(max(a, 0), _W - 1), min(max(b, 0), _H - 1)]

    p = (g(i, j) * (1 - u) * (1 - v) + g(i + 1, j) * u * (1 - v)
         + g(i, j + 1) * (1 - u) * v + g(i + 1, j + 1) * u * v)
    return (255 - p) / 4.0


def relief(x, y, r):
    hs = [terrain(x + r * k / 3 * math.cos(a), y + r * k / 3 * math.sin(a))
          for k in range(4) for a in [n * math.pi / 6 for n in range(12)]]
    return max(hs) - min(hs), min(hs)


def fmt(v):
    return ('%.2f' % v).rstrip('0').rstrip('.')


def process(path, write):
    lines = open(path, encoding='latin-1').read().split('\n')
    objs = []
    for n, line in enumerate(lines):
        if not line.startswith(('CreateObject ', 'CreatePower ')):
            continue
        t = re.search(r' type=(\w+)', line).group(1)
        m = re.search(r' pos=([-\d.]+);([-\d.]+);([-\d.]+)', line)
        objs.append((n, t, float(m.group(1)), float(m.group(2)), float(m.group(3)), line.startswith('CreatePower')))
    units = [(t, x, z) for _, t, x, _, z, power in objs if not power and t not in FIXED and t != 'Me']
    report = []
    ok = True
    for n, t, x, y, z, power in objs:
        if power:
            continue   # cells ride inside their bot (CreatePower follows the bot that carries it)
        nx, nz = MOVES.get((t, int(x), int(z)), (x, z))
        if t not in FIXED and t != 'Me':
            continue
        h = terrain(nx, nz)
        r = RADIUS.get(t, 4.0)
        rel, low = relief(nx, nz, min(r, 15.0))
        near = min((math.hypot(nx - ux, nz - uz) for _, ux, uz in units if abs(ux) < 5000), default=1e9)
        warn = []
        if low < WATER + DRY_MARGIN:
            warn.append('WET (lowest %.1f m, water %.0f)' % (low, WATER))
        if near < r + 8 and t != 'AlienNest':
            warn.append('CLOSE to a unit start (%.0f m)' % near)
        if warn:
            ok = False
        report.append('  %-12s %s;%s;%s -> %s;%s;%s  relief %.1f m over r=%.0f, nearest unit start %.0f m%s'
                      % (t, fmt(x), fmt(y), fmt(z), fmt(nx), fmt(h), fmt(nz), rel, min(r, 15.0), near,
                         ('  ' + '; '.join(warn)) if warn else ''))
        new = re.sub(r' pos=[-\d.]+;[-\d.]+;[-\d.]+', ' pos=%s;%s;%s' % (fmt(nx), fmt(h), fmt(nz)), lines[n], count=1)
        lines[n] = new
    print(path)
    print('\n'.join(report))
    if write and ok:
        open(path, 'w', encoding='latin-1').write('\n'.join(lines))
    elif write:
        print('  NOT WRITTEN (warnings above)')
    return ok


if __name__ == '__main__':
    args = sys.argv[1:]
    check = '--check' in args
    paths = [a for a in args if a != '--check']
    if not paths:
        sys.exit(__doc__)
    results = [process(p, not check) for p in paths]
    sys.exit(0 if all(results) else 1)
