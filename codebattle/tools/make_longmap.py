#!/usr/bin/env python3
"""Write the long duel map: levels/battles/chapter001/level005 (relief.png, res.png, scene.txt).

The map is made here from formulas (no stock image is read): 161 x 161 px at 5 m per px over -400..+400, rows from
+y (north) down, height = (255 - grey) / 4 m (CTerrain::LoadRelief), water at 8 m. It mirrors itself exactly across
the river (y -> -y), so neither side is favoured; it does not mirror in x (the two flanks differ).

  y = +-85          the builders' start ("home"); the stock map has +-40. Everything of a base keeps its place
                    relative to home (tools/make_saves.py --map long), so the bases are 170 m apart instead of 80
                    and a unit's trip from its factory to the enemy's yard is ~200 m instead of ~110.
  plateau           |x| <= 34, |y| 73..141, flat at 12 m, 2.7 m over the lowland (a bank all round, as the stock
                    plateaus have toward the river: the defender shoots down); power source |x| <= 30, |y| 75..135
  Titanium          under the Derrick at (0, +-102.5)
  the middle way    |x| < ~35 between the plateaus: open lowland at ~9.3 m and a shallow ford. Short, and in full
                    view of the enemy's plateau.
  the ridges        two walls beside the middle way (x ~ -52 and ~ +52, |y| 30..96), too steep to drive over and
                    high enough to stop a shot
  the west valley   x -70..-120: a way round behind the west ridge, from a base's west gate (|y| 104..138) down
                    to its own ford and up to the other base's west gate. About twice the middle way.
  the east valley   the same in the east, and the east ridge has a saddle at |y| ~ 58 that a ground unit can cross:
                    a way in and out of the middle way half-way down
  the rim           hills to 35-50 m around all of it

usage: make_longmap.py [--plat <m>] [--preview <png>] <level005 dir>     (also needs the stock level_common.txt and level004's
       scene.txt, found relative to this file, for scene.txt)
"""
import math
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
N = 161
STEP = 5.0
HALF = (N - 1) * STEP / 2
WATER = 8.0
SHIFT = 45.0                # every base object sits this much farther from the river than on the stock map
PLAT = 12.0                 # the plateaus stand 2.7 m over the lowland (stock: 10.5 = 2.5 m over the water, 3-7 m
                            # over the river bed). Chosen by games at 10.5, 11, 11.5, 12 and 13 m: codebattle/README.md 4s


def sm(a, b, t):
    """smoothstep: 0 at a, 1 at b"""
    if a == b:
        return 1.0 if t >= a else 0.0
    u = min(max((t - a) / (b - a), 0.0), 1.0)
    return u * u * (3 - 2 * u)


def lerp(a, b, t):
    return a + (b - a) * t


def noise(x, y, k):
    """smooth noise in -1..1 from a fixed sum of sines (no random generator: the same image everywhere)"""
    s = 0.0
    for i in range(1, 6):
        a = 1.7 * i + k * 2.3
        fx = 0.011 * i * math.cos(a) + 0.006 * math.sin(3.1 * a)
        fy = 0.011 * i * math.sin(a) + 0.006 * math.cos(2.3 * a)
        s += math.sin(x * fx * 2 + y * fy * 2 + 4.1 * a) / i
    return s / 2.2833


def ridge(x, yy, xc, top, saddle):
    """a wall along y at x = xc, |y| 30..96; saddle > 0 lowers it around |y| = 58"""
    along = sm(26, 38, yy) * (1 - sm(88, 100, yy))
    d = abs(x - xc) / 16.0
    if d >= 1 or along <= 0:
        return 0.0
    h = top * along * (0.5 + 0.5 * math.cos(math.pi * d))
    if saddle > 0:
        g = max(0.0, 1 - abs(yy - 58) / 14.0)
        h *= 1 - saddle * g * g * (3 - 2 * g)
    return h


def height(x, y):
    yy = abs(y)
    ax = abs(x)
    # lowland: dry, a little above the water, gently uneven
    h = 9.3 + 0.45 * noise(x, yy, 1)
    # the valleys' floors rise a little away from the river
    h += 1.2 * sm(60, 140, yy) * sm(60, 80, ax)
    # ridges
    h += ridge(x, yy, -52, 17.0, 0.0)
    h += ridge(x, yy, 52, 15.0, 0.80)
    # low shoulders that narrow the middle way toward the ford
    h += 2.0 * sm(24, 36, ax) * (1 - sm(40, 52, ax)) * sm(20, 30, yy) * (1 - sm(34, 46, yy))
    # the rim: hills around all of it, on a rounded, uneven outline (a superellipse through the valleys' outer
    # edges and the bases' backs), and the hill that closes a base's rear
    e = ((ax / 158.0) ** 4 + (yy / 182.0) ** 4) ** 0.25 + 0.035 * noise(x * 2.1, yy * 2.1, 5)
    out = (e - 0.93) / 0.33
    out = max(out, sm(142, 152, yy) * (1 - sm(40, 64, ax)) * 0.55)
    o = sm(0, 1, out)
    h += o * (27 + 13 * noise(x * 1.3, yy * 1.3, 2) + 3 * noise(x * 2.4, yy * 2.4, 6))
    h += 6 * sm(1, 2.5, out) * (1 + noise(x, yy, 3))
    # the river: wet where |y| < ~19; fords in the middle way and in both valleys
    if yy < 26:
        bed = 3.5 + 1.2 * noise(x, 0, 4)
        ford = max(1 - sm(18, 30, ax), sm(66, 78, ax) * (1 - sm(108, 120, ax)))
        bed = lerp(bed, 6.6, ford)
        t = sm(8, 26, yy)
        h = lerp(bed, h, t)
    # the plateau: exactly flat, a bank of 9 m down to the ground around it
    dx = max(ax - 34, 0.0)
    dy = max(73 - yy, yy - 141, 0.0)
    pm = 1 - sm(0, 9, math.hypot(dx, dy))
    h = lerp(h, PLAT, pm)
    return min(max(h, 0.0), 63.75)


def build():
    rows = []
    for j in range(N // 2 + 1):                 # north half, row 0 = y +400; row 80 = y 0
        y = HALF - j * STEP
        rows.append([round(height(i * STEP - HALF, y) * 4) / 4 for i in range(N)])
    return rows + [list(r) for r in rows[-2::-1]]   # the south half is the mirror image


def write_relief(rows, path):
    im = Image.new('RGB', (N, N))
    px = im.load()
    for j in range(N):
        for i in range(N):
            g = int(round(255 - 4 * rows[j][i]))
            px[i, j] = (g, g, g)
    im.save(path, optimize=True)


def write_res(path):
    """white = nothing, green = underground power (the plateaus), red = Titanium (under the Derricks)"""
    im = Image.new('RGBA', (N, N), (255, 255, 255, 255))
    px = im.load()
    for j in range(N):
        y = HALF - j * STEP
        for i in range(N):
            x = i * STEP - HALF
            if abs(x) <= 30 and 75 <= abs(y) <= 135:
                px[i, j] = (0, 255, 0, 255)
            if x == 0 and abs(y) in (100, 105):
                px[i, j] = (255, 0, 0, 255)
    im.save(path, optimize=True)


def write_scene(path):
    """level004's scene with the stock common file's lines in place of the #Include, and this level's own images"""
    data = os.path.join(HERE, '..', '..', 'autocolobot', 'colobot', 'data', 'levels', 'battles', 'level_common.txt')
    l4 = os.path.join(HERE, '..', 'level', 'levels', 'battles', 'chapter001', 'level004', 'scene.txt')
    common = []
    for line in open(data):
        line = line.rstrip('\n')
        if line.startswith('TerrainRelief '):
            line = 'TerrainRelief image="%lvl%/relief.png" factor=1.0'
        elif line.startswith('TerrainResource '):
            line = 'TerrainResource image="%lvl%/res.png"'
        elif line.startswith('Instructions '):
            line = 'Instructions name="%lvl%/help/help.%lng%.txt"'
        common.append(line)
    out = []
    for line in open(l4):
        line = line.rstrip('\n')
        if line.startswith('Title.E '):
            line = 'Title.E text="Code battle - the long map (autocolobot)"'
        elif line.startswith('Resume.E '):
            line = ('Resume.E text="A map of its own: the bases 170 m apart (the stock map: 80), an open middle way, '
                    'a ridge on each side of it and a valley behind each ridge. The north is the south\'s mirror image. '
                    'Both teams run CBOT programs from the start; a neutral referee logs the battle and ends it."')
        elif line.startswith('// Map, sky, terrain'):
            out.append('// The stock code-battle levels\' common file (levels/battles/level_common.txt) line for line, but for the')
            out.append('// relief and the resource map, which are this level\'s own (tools/make_longmap.py writes all three files).')
            continue
        elif line.startswith('// exactly the stock code-battle'):
            continue
        elif line.startswith('#Include '):
            out += common
            continue
        out.append(line)
    open(path, 'w').write('\n'.join(out) + '\n')


def preview(rows, path):
    k = 5
    im = Image.new('RGB', (N * k, N * k))
    px = im.load()
    for j in range(N):
        for i in range(N):
            h = rows[j][i]
            if h < WATER:
                c = (40, 90 + int(h * 10), 200)
            elif h < 10.6:
                c = (90, 170, 80)
            elif abs(h - PLAT) < 0.1:
                c = (190, 200, 120)
            else:
                v = min(int((h - 10) * 5), 150)
                c = (120 + v // 2, 110 + v // 2, 90 + v)
            # slope shading
            if 0 < i < N - 1 and 0 < j < N - 1:
                s = math.hypot(rows[j][i + 1] - rows[j][i - 1], rows[j + 1][i] - rows[j - 1][i]) / 10.0
                if s > 0.45:
                    c = tuple(int(u * 0.55) for u in c)
            for a in range(k):
                for b in range(k):
                    px[i * k + a, j * k + b] = c
    im.save(path)


if __name__ == '__main__':
    args = sys.argv[1:]
    prev = None
    if args[:1] == ['--plat']:              # try another plateau height (m); the committed level is PLAT's
        PLAT = float(args[1])
        args = args[2:]
    if args[:1] == ['--preview']:
        prev = args[1]
        args = args[2:]
    out = args[0]
    os.makedirs(os.path.join(out, 'help'), exist_ok=True)
    rows = build()
    assert all(rows[j] == rows[N - 1 - j] for j in range(N)), 'not a mirror image'
    write_relief(rows, os.path.join(out, 'relief.png'))
    write_res(os.path.join(out, 'res.png'))
    write_scene(os.path.join(out, 'scene.txt'))
    if prev:
        preview(rows, prev)
    flat = [(i * STEP - HALF, HALF - j * STEP) for j in range(N) for i in range(N) if rows[j][i] == PLAT]
    wet = sum(1 for r in rows for h in r if h < WATER)
    print('level005 in %s: %d flat plateau px, %d wet px (%.1f %%), heights %.2f..%.2f' % (
        out, len(flat), wet, 100.0 * wet / N / N, min(map(min, rows)), max(map(max, rows))))
