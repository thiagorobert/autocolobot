#!/usr/bin/env python3
"""Seeded vegetation for the Volcano Arena: writes a block of CreateObject lines to append to a data.sav.

Drafted by research worker veg-01 (2026-12-08, ~/orchestrator/topics/autocolobot-vegetation/result-01.md). Output
volcano-arena/vegetation/<name>.sav, appended to the installed data.sav by run_volcano.sh when VEG is set (VEG=1 =
the variant's `veg` file, VEG=<name>); off by default since 2026-12-09 (vegetation parked).

Why a save block: the volcano is always loaded from data.sav, and while a save is read the scene's own
CreateObject lines are skipped (robotmain.cpp:3573 `&& m_sceneReadPath.empty()`). IOReadObject then sets
pos (y included) and angle from the save line (robotmain.cpp:4960), so y must be the terrain height.
`pos`, `angle` (3 values, degrees) and `id` are mandatory in a save line (AsPoint()/AsInt() without default).

Collision classes (engine, verified in source):
  D  no crash sphere           Greenery5,6,7 (clover), Greenery19 (fern): nothing bumps; vehicles jostle them.
  A  ants/queens/wasps pass    Greenery0-4, 8-18, Mushroom1: CObject::CanCollideWith (object.cpp:131-136)
                               skips PLANT0-19/MUSHROOM1-2 for aliens; tanks and the astronaut bump.
  S  solid                     Tree0-3, MegaStalk0-4: everyone bumps (crash spheres in object_factory.cpp).
  None of them stops a shot: SearchObjectGun skips objects that are neither Damageable nor bulletWall
  (particle.cpp:3606). Excluded: Tree4 (no tree4.mod), Tree5 (57-m giant), Mushroom2 (CAutoMush fires
  PARTIGUN2 spores, 0.1 damage, at bots/buildings within 12.5 m), MegaStalk5 (auto + particles),
  Quartz (crystals), Teen* (toy-room models).

--clip0 writes clip=0 on A/S plants. That only helps with a one-line engine change (CPhysics::ObjectAdapt
ignores obstacles whose GetCollisions() is false); today `clip` only switches off the MOVER's own collisions.

usage: veg_generate.py [--seed N] [--density F] [--count N] [--palette deco|safe|full] [--clip0] [--id-base N]
                       [--saves data.sav ...] [--visits visit_grid.txt] [--out veg.sav] [--preview veg.png]
  deco  class D only, anywhere outside the hard exclusions (headless balance unchanged)
  safe  class D in the battle zones; A and S only in quiet zones (no engine change; default)
  full  every class outside the hard exclusions, bushes and groves on the cone too; trees >= TREE_AXIS_HW m
        and other plants >= CORE_HW m from the corridor axis. Without --clip0 (human decision 12-08) trees and
        bushes keep their crash spheres: tanks bump into them and can get stuck (the tank and flyer
        scripts unstick themselves at CBOT level). This makes vegetation part of the scenario.
"""

import argparse
import math
import os
import random
import re
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
HEIGHTMAP = os.path.join(HERE, '..', 'textures', 'relief_volcano_big.png')   # as installed in volcano-arena/tools/
if not os.path.exists(HEIGHTMAP):
    HEIGHTMAP = '/workspace/autocolobot/volcano-arena/textures/relief_volcano_big.png'
WATER = 8.0            # TerrainWater level (CBOT m)
START = (630.0, -615.0)  # tank block centre (ids 150-155 at x 600..660, z -630..-600)
CENTRE = (0.0, 0.0)    # queens' plateau

# type: (class, model radius m, height m)  -- radius/height from the .mod files (tools/mod_bbox.py)
TYPES = {
    'Greenery5': ('D', 1.1, 0.9), 'Greenery6': ('D', 1.2, 1.2), 'Greenery7': ('D', 1.2, 1.2),
    'Greenery19': ('D', 4.7, 3.2),
    'Greenery0': ('A', 3.4, 4.6), 'Greenery1': ('A', 4.2, 4.1), 'Greenery2': ('A', 3.6, 4.8),
    'Greenery3': ('A', 3.1, 3.5), 'Greenery4': ('A', 3.7, 4.1),
    'Greenery8': ('A', 1.7, 4.5), 'Greenery9': ('A', 1.4, 4.0),
    'Greenery10': ('A', 3.0, 6.6), 'Greenery11': ('A', 3.0, 5.5), 'Greenery12': ('A', 3.2, 3.9),
    'Greenery13': ('A', 4.7, 7.4), 'Greenery14': ('A', 3.4, 5.5),
    'Greenery15': ('A', 4.0, 6.3), 'Greenery16': ('A', 4.8, 6.9), 'Greenery17': ('A', 6.0, 7.7),
    'Greenery18': ('A', 3.0, 4.0), 'Mushroom1': ('A', 1.3, 2.2),
    'Tree0': ('S', 4.2, 8.9), 'Tree1': ('S', 4.2, 9.9), 'Tree2': ('S', 5.9, 9.3), 'Tree3': ('S', 3.9, 8.4),
    'MegaStalk0': ('S', 3.7, 6.0), 'MegaStalk1': ('S', 3.3, 7.4), 'MegaStalk2': ('S', 2.9, 6.8),
    'MegaStalk3': ('S', 4.7, 9.5), 'MegaStalk4': ('S', 7.2, 13.9),
}
# Factory scale (object_factory.cpp CreateRoot: SetScale(2.0f)); radius/height above already include it.
BASE_SCALE = {'MegaStalk0': 2.0, 'MegaStalk1': 2.0, 'MegaStalk2': 2.0, 'MegaStalk3': 2.0, 'MegaStalk4': 2.0}
# Patch families (stock levels cluster one family per patch: ferns 15-19, bushes 0-4, stalks together).
FAMILIES = {
    'clover': (['Greenery5', 'Greenery6', 'Greenery7', 'Greenery19'], [3, 3, 3, 1], (4, 10)),
    'fern_d': (['Greenery19', 'Greenery5', 'Greenery7'], [4, 1, 1], (2, 5)),
    'fern':   (['Greenery15', 'Greenery16', 'Greenery17', 'Greenery18', 'Greenery19'], [3, 3, 2, 3, 2], (3, 8)),
    'bush':   (['Greenery0', 'Greenery1', 'Greenery2', 'Greenery3', 'Greenery4', 'Greenery5'], [3, 3, 3, 3, 2, 2], (3, 7)),
    'succ':   (['Greenery10', 'Greenery11', 'Greenery12', 'Greenery13', 'Greenery14'], [1] * 5, (2, 5)),
    'grove':  (['Tree0', 'Tree1', 'Tree2', 'Tree3', 'Greenery15', 'Greenery16', 'Greenery18', 'Mushroom1'],
               [3, 3, 2, 3, 2, 2, 2, 1], (6, 14)),
    'stalks': (['MegaStalk0', 'MegaStalk1', 'MegaStalk2', 'MegaStalk3', 'MegaStalk4', 'Greenery15'], [2, 2, 2, 2, 1, 2], (2, 5)),
}
# Biome -> (patch probability before noise, family weights)
BIOMES = {
    'cone':  (0.55, {'fern_d': 3, 'clover': 2, 'fern': 2, 'succ': 1}),
    'shore': (0.50, {'clover': 3, 'fern_d': 2, 'bush': 1}),
    'rim':   (0.75, {'grove': 5, 'fern': 3, 'bush': 2, 'stalks': 1, 'clover': 1}),
}
# 'full' palette: trees and bushes on the cone too (human 12-08: "trees and bushes beside the fight")
BIOMES_FULL = dict(BIOMES, cone=(0.55, {'fern': 3, 'bush': 3, 'grove': 2, 'fern_d': 1, 'clover': 1, 'succ': 1}))
SLOPE_MAX = {'D': 0.70, 'A': 0.50, 'S': 0.35}   # rise/run
DRY = {'D': 1.5, 'A': 2.0, 'S': 3.0}            # metres above the water, lowest point of the footprint
PLATEAU_R = 165.0     # bare summit (queens at +-20,0; 68% of ant samples at r<160)
CORE_HW = 30.0        # tank corridor core: nothing (tanks 89% within 60 m of the axis)
TREE_AXIS_HW = 40.0   # 'full': no tree/stalk (class S) closer to the axis: an 80-m lane stays open
LANE_HW = 250.0       # corridor lane: class D only in 'safe' (tanks 97% within 250 m)
BATTLE_R = 470.0      # the cone: class D only in 'safe' (ants 99.9% at r<450)
START_ZONE = 350.0    # around the tank start/base: class D only in 'safe'
SEEN_BAND = 600.0     # autocam DeepView is 600 m; plants farther than this from the axis are background
NEAR_BAND = 250.0     # the autocam frames the fight from ~46 m: most screen time is within 250 m of the tank path
# patch weight by visibility: near (axis < 250 m or the cone) 1.0, mid (250-600 m) 0.45, far 0.15 (x0.5 beyond r=1300)
W_NEAR, W_MID, W_FAR = 1.0, 0.45, 0.15


class Terrain:
    def __init__(self, path):
        im = Image.open(path)
        self.W, self.H = im.size
        self.px = im.load()

    def h(self, x, z):   # same convention as ground_objects.terrain (bilinear, 5 m/pixel, +z = up the image)
        fx = (x + 1600) / 5.0
        fy = self.H - 1 - (z + 1600) / 5.0
        i, j = int(math.floor(fx)), int(math.floor(fy))
        u, v = fx - i, fy - j

        def g(a, b):
            return self.px[min(max(a, 0), self.W - 1), min(max(b, 0), self.H - 1)]
        p = (g(i, j) * (1 - u) * (1 - v) + g(i + 1, j) * u * (1 - v)
             + g(i, j + 1) * (1 - u) * v + g(i + 1, j + 1) * u * v)
        return (255 - p) / 4.0

    def slope(self, x, z, d=5.0):
        return math.hypot(self.h(x + d, z) - self.h(x - d, z), self.h(x, z + d) - self.h(x, z - d)) / (2 * d)

    def low(self, x, z, r):   # lowest terrain over the footprint ring
        return min([self.h(x, z)] + [self.h(x + r * math.cos(a), z + r * math.sin(a))
                                     for a in [k * math.pi / 4 for k in range(8)]])


def axis_dist(x, z):
    L2 = START[0] ** 2 + START[1] ** 2
    t = max(0.0, min(1.0, (x * START[0] + z * START[1]) / L2))
    return math.hypot(x - START[0] * t, z - START[1] * t)


class Noise:   # seeded value noise, 3 octaves, ~[0,1]
    def __init__(self, rng, cell=320.0):
        self.cell = cell
        self.g = {}
        self.seed = rng.randrange(1 << 30)

    def _v(self, i, j):   # deterministic per (seed, lattice point)
        if (i, j) not in self.g:
            self.g[(i, j)] = random.Random((i * 73856093) ^ (j * 19349663) ^ self.seed).random()
        return self.g[(i, j)]

    def _one(self, x, z, cell):
        fx, fz = x / cell, z / cell
        i, j = math.floor(fx), math.floor(fz)
        u, v = fx - i, fz - j
        u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
        a, b = self._v(i, j), self._v(i + 1, j)
        c, d = self._v(i, j + 1), self._v(i + 1, j + 1)
        return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v

    def __call__(self, x, z):
        return (0.55 * self._one(x, z, self.cell) + 0.30 * self._one(x + 999, z, self.cell / 2.3)
                + 0.15 * self._one(x, z - 777, self.cell / 5.1))


def smoothstep(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def poisson_disc(rng, r, lo, hi, k=20):
    """Bridson Poisson-disc sampling in the square [lo, hi]^2."""
    cell = r / math.sqrt(2)
    n = int(math.ceil((hi - lo) / cell))
    grid = {}
    p0 = (rng.uniform(lo, hi), rng.uniform(lo, hi))
    pts, active = [p0], [p0]
    grid[(int((p0[0] - lo) / cell), int((p0[1] - lo) / cell))] = p0
    while active:
        idx = rng.randrange(len(active))
        px, pz = active[idx]
        for _ in range(k):
            a = rng.uniform(0, 2 * math.pi)
            d = rng.uniform(r, 2 * r)
            x, z = px + d * math.cos(a), pz + d * math.sin(a)
            if not (lo <= x < hi and lo <= z < hi):
                continue
            gi, gj = int((x - lo) / cell), int((z - lo) / cell)
            if any(math.hypot(x - q[0], z - q[1]) < r
                   for di in (-2, -1, 0, 1, 2) for dj in (-2, -1, 0, 1, 2)
                   for q in [grid.get((gi + di, gj + dj))] if q):
                continue
            grid[(gi, gj)] = (x, z)
            pts.append((x, z))
            active.append((x, z))
            break
        else:
            active.pop(idx)
    return pts


def read_saves(paths):
    ids, objs = set(), []
    for p in paths:
        for line in open(p, encoding='latin-1'):
            if not line.startswith(('CreateObject ', 'CreatePower ')):
                continue
            m = re.search(r' id=(\d+)', line)
            if m:
                ids.add(int(m.group(1)))
            t = re.search(r' type=(\w+)', line).group(1)
            q = re.search(r' pos=([-\d.]+);([-\d.]+);([-\d.]+)', line)
            if line.startswith('CreateObject ') and q:
                objs.append((t, float(q.group(1)), float(q.group(3))))
    return ids, objs


FOOT = {'SpaceShip': 18.4, 'PowerStation': 6.0, 'RepairCenter': 6.0, 'AlienNest': 4.0, 'Me': 2.0,
        'TrackedShooter': 3.0, 'WingedShooter': 3.0, 'AlienQueen': 8.0, 'AlienAnt': 2.0}


class Zones:
    def __init__(self, terrain, objs, visits, palette):
        self.t = terrain
        self.palette = palette
        self.hard = []      # (x, z, r): nothing
        self.soft = []      # (x, z, r): class D only
        for t, x, z in objs:
            f = FOOT.get(t, 4.0)
            if t == 'AlienAnt':
                self.soft.append((x, z, 12.0))
            else:
                self.hard.append((x, z, f + 15.0))
        self.visited = set()
        if visits:
            for line in open(visits):
                i, j, c = map(int, line.split())
                self.visited.add((i, j))

    def near_visit(self, x, z, r=40.0):
        if not self.visited:
            return False
        i0, j0 = int(math.floor(x / 25)), int(math.floor(z / 25))
        k = int(math.ceil(r / 25))
        return any((i, j) in self.visited for i in range(i0 - k, i0 + k + 1) for j in range(j0 - k, j0 + k + 1))

    def biome(self, x, z):
        r = math.hypot(x, z)
        h = self.t.h(x, z)
        if h < WATER + 1.5 or r < PLATEAU_R:
            return None
        if h < WATER + 5.0:
            return 'shore'
        return 'cone' if r < BATTLE_R else 'rim'

    def allowed(self, cls, x, z):
        """Is a plant of collision class cls allowed at x, z (zones only; terrain checked separately)?"""
        if math.hypot(x, z) < PLATEAU_R or axis_dist(x, z) < CORE_HW:
            return False
        if any(math.hypot(x - a, z - b) < r for a, b, r in self.hard):
            return False
        if self.palette == 'full' and cls == 'S' and axis_dist(x, z) < TREE_AXIS_HW:
            return False   # keep a lane open: obstacles beside the corridor, not a wall across it
        if cls == 'D' or self.palette == 'full':
            return True
        if self.palette == 'deco':
            return False
        # 'safe': A/S only where no unit goes (zones measured from 90 logged v5 games, tools/visit_map.py)
        if any(math.hypot(x - a, z - b) < r for a, b, r in self.soft):
            return False
        if math.hypot(x, z) < BATTLE_R or axis_dist(x, z) < LANE_HW:
            return False
        if math.hypot(x - START[0], z - START[1]) < START_ZONE:
            return False
        if self.near_visit(x, z):
            return False
        return True


def pick(rng, names, weights):
    return rng.choices(names, weights=weights, k=1)[0]


def place_patch(rng, t, z, cx, cz, fam, kmax=None):
    """One patch of family fam around (cx, cz): [(name, x, z, radius, scale)], terrain/zone/spacing checked."""
    names, weights, (kmin, kmax0) = FAMILIES[fam]
    k = rng.randint(kmin, min(kmax0, kmax) if kmax else kmax0)
    rp = 5.0 + 3.0 * math.sqrt(k)
    placed = []
    for _ in range(k * 12):
        if len(placed) >= k:
            break
        name = pick(rng, names, weights)
        cls, rad, _h = TYPES[name]
        if not z.allowed(cls, cx, cz):     # zone forbids this class here: fall back to class D
            name = pick(rng, *zip(*[(n, wt) for n, wt in zip(names, weights) if TYPES[n][0] == 'D'])) \
                if any(TYPES[n][0] == 'D' for n in names) else pick(rng, ['Greenery19', 'Greenery5', 'Greenery7'], [3, 2, 2])
            cls, rad, _h = TYPES[name]
        a = rng.uniform(0, 2 * math.pi)
        d = rp * math.sqrt(rng.random())
        x, zz = cx + d * math.cos(a), cz + d * math.sin(a)
        s = rng.uniform(0.85, 1.25) if cls != 'S' else rng.uniform(0.9, 1.3)
        if not z.allowed(cls, x, zz):
            continue
        if t.slope(x, zz) > SLOPE_MAX[cls] or t.low(x, zz, rad * s * 0.6) < WATER + DRY[cls]:
            continue
        if any(math.hypot(x - q[1], zz - q[2]) < (rad * s + q[3]) * 0.55 for q in placed):
            continue
        placed.append((name, x, zz, rad * s, s))
    return placed


def corridor_patches(rng, t, z, step=55.0, off=(35.0, 90.0)):
    """'full': small bush/tree clumps beside the start->plateau corridor, alternating sides (random flips),
    every ~step m along the axis from the plateau edge to the start zone, CORE_HW..off[1] m off the axis."""
    L = math.hypot(START[0] - CENTRE[0], START[1] - CENTRE[1])
    ux, uz = (START[0] - CENTRE[0]) / L, (START[1] - CENTRE[1]) / L
    nx, nz = -uz, ux
    out, side = [], 1
    d = PLATEAU_R + 20.0
    while d < L - 60.0:
        side = -side if rng.random() < 0.75 else side
        o = side * rng.uniform(*off)
        cx, cz = CENTRE[0] + ux * d + nx * o, CENTRE[1] + uz * d + nz * o
        fam = 'bush' if rng.random() < 0.6 else 'grove'
        placed = place_patch(rng, t, z, cx, cz, fam, kmax=6)
        if placed:
            out.append(placed)
        d += step * rng.uniform(0.7, 1.3)
    return out


def generate(args):
    rng = random.Random(args.seed)
    t = Terrain(args.heightmap)
    ids, objs = read_saves(args.saves)
    z = Zones(t, objs, args.visits, args.palette)
    noise = Noise(rng)
    plants, patches = [], []
    centres = poisson_disc(rng, 45.0, -1590.0, 1590.0)
    for cx, cz in centres:
        b = z.biome(cx, cz)
        if b is None:
            continue
        p_patch, fam_w = (BIOMES_FULL if args.palette == 'full' else BIOMES)[b]
        ad = axis_dist(cx, cz)
        w = W_NEAR if (ad < NEAR_BAND or math.hypot(cx, cz) < BATTLE_R) else W_MID if ad < SEEN_BAND else W_FAR
        if math.hypot(cx, cz) > 1300:
            w *= 0.5
        if b == 'cone':   # bare summit: fade in from the plateau edge
            w *= smoothstep(PLATEAU_R, PLATEAU_R + 110, math.hypot(cx, cz))
        keep = p_patch * w * args.density * smoothstep(0.40, 0.62, noise(cx, cz))
        if rng.random() >= keep:
            continue
        fams = list(fam_w)
        fam = pick(rng, fams, [fam_w[f] for f in fams])
        placed = place_patch(rng, t, z, cx, cz, fam)
        if placed:
            patches.append(placed)
    if args.count and sum(map(len, patches)) > args.count:   # fps budget: drop whole patches, keep clustering
        order = list(range(len(patches)))
        rng.shuffle(order)
        keep, n = set(), 0
        for i in order:
            if n + len(patches[i]) <= args.count:
                keep.add(i)
                n += len(patches[i])
        patches = [p for i, p in enumerate(patches) if i in keep]
    if args.palette == 'full' and args.corridor:   # obstacles beside the corridor, outside the --count cap
        patches.extend(corridor_patches(rng, t, z))
    for placed in patches:
        plants.extend(placed)
    out = []
    nid = args.id_base
    for name, x, zz, r, s in plants:
        while nid in ids:
            nid += 1
        cls = TYPES[name][0]
        sl = t.slope(x, zz)
        base = min(1.5, 0.5 * r) if cls != 'S' else 1.0
        y = t.h(x, zz) - 0.15 - sl * base       # sink the downhill edge into the slope, never float
        zs = s * BASE_SCALE.get(name, 1.0)    # a saved zoom= REPLACES the factory scale (COldObject::Read)
        line = ('CreateObject type=%s id=%d pos=%.2f;%.2f;%.2f angle=0;%.0f;0 zoom=%.2f;%.2f;%.2f'
                % (name, nid, x, y, zz, random.Random(nid ^ args.seed).uniform(0, 360), zs, zs, zs))
        if args.clip0 and cls != 'D':
            line += ' clip=0'
        out.append((name, cls, x, zz, line))
        ids.add(nid)
        nid += 1
    return t, z, out


def preview(t, z, out, path):
    S = 641
    im = Image.new('RGB', (S, S))
    px = im.load()
    for j in range(S):
        for i in range(S):
            h = (255 - t.px[i, j]) / 4.0
            if h < WATER:
                px[i, j] = (30, 60, 120)
            else:
                g = int(60 + 3 * h)
                px[i, j] = (g, g, g)
    d = ImageDraw.Draw(im)

    def P(x, zz):
        return ((x + 1600) / 5.0, S - 1 - (zz + 1600) / 5.0)
    d.line([P(*START), P(*CENTRE)], fill=(255, 200, 0), width=1)
    for a, b, r in z.hard:
        x0, y0 = P(a - r, b + r); x1, y1 = P(a + r, b - r)
        d.ellipse([x0, y0, x1, y1], outline=(255, 0, 0))
    col = {'D': (150, 255, 120), 'A': (0, 170, 60), 'S': (0, 90, 30)}
    for name, cls, x, zz, _ in out:
        u, v = P(x, zz)
        d.rectangle([u - 1, v - 1, u + 1, v + 1], fill=col[cls])
    im.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--density', type=float, default=1.0)
    ap.add_argument('--palette', choices=['deco', 'safe', 'full'], default='safe')
    ap.add_argument('--clip0', action='store_true')
    ap.add_argument('--corridor', type=int, default=1, help="'full': bush/tree clumps beside the corridor (0 = off)")
    ap.add_argument('--count', type=int, default=0, help='cap the total (drops whole patches)')
    ap.add_argument('--id-base', type=int, default=20000)
    ap.add_argument('--saves', nargs='*', default=[])
    ap.add_argument('--visits')
    ap.add_argument('--heightmap', default=HEIGHTMAP)
    ap.add_argument('--out')
    ap.add_argument('--preview')
    args = ap.parse_args()
    t, z, out = generate(args)
    counts = {}
    for name, cls, x, zz, _ in out:
        counts[name] = counts.get(name, 0) + 1
    by_cls = {c: sum(1 for o in out if o[1] == c) for c in 'DAS'}
    seen = sum(1 for o in out if axis_dist(o[2], o[3]) < SEEN_BAND)
    sys.stderr.write('%d plants (D %d, A %d, S %d), %d within %d m of the corridor axis; ids %d..%d\n'
                     % (len(out), by_cls['D'], by_cls['A'], by_cls['S'], seen, SEEN_BAND, args.id_base,
                        args.id_base + len(out) - 1))
    sys.stderr.write('  ' + ' '.join('%s:%d' % kv for kv in sorted(counts.items())) + '\n')
    zc = {}
    for name, cls, x, zz, _ in out:
        r = math.hypot(x, zz)
        k = ('cone r<470' if r < BATTLE_R else 'lane<250' if axis_dist(x, zz) < LANE_HW else
             'start<350' if math.hypot(x - START[0], zz - START[1]) < START_ZONE else
             'rim 470-1300' if r < 1300 else 'outer >1300')
        zc.setdefault(k, {}).setdefault(cls, 0)
        zc[k][cls] += 1
    sys.stderr.write('  zones: ' + '  '.join('%s %s' % (k, v) for k, v in sorted(zc.items())) + '\n')
    text = ('// vegetation: veg_generate.py --seed %d --density %g --count %d --palette %s%s%s (%d objects)\n'
            % (args.seed, args.density, args.count, args.palette, ' --clip0' if args.clip0 else '',
               ' --corridor 0' if args.palette == 'full' and not args.corridor else '', len(out))
            + '\n'.join(o[4] for o in out) + '\n')
    if args.out:
        open(args.out, 'w', encoding='latin-1').write(text)
    else:
        sys.stdout.write(text)
    if args.preview:
        preview(t, z, out, args.preview)


if __name__ == '__main__':
    main()
