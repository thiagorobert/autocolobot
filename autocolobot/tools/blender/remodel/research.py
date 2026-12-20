"""ResearchCenter: drum building (search1.mod), antenna mast (search2.mod, part 1 at (0,13,0), turns about the
vertical) and the dish (search3.mod, part 2 on the mast at (0,4,0), tilted 35 degrees). Power cell slot at (7.5,3,0).
blender -b --python research.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *


def build(out, bake=True):
    m = Model('research', 66, 1024, ao_dist=4.0, grid=(0, 0, 0))
    m.part(0, 'search1.mod')
    m.part(1, 'search2.mod', (60.0, 0.0, 33.0))   # mast and dish are baked away from the roof: they turn
    dish = Matrix.Translation((60.0, 20.0, 37.0)) @ Matrix.Rotation(math.radians(-35.0), 4, 'Y')
    m.part(2, 'search3.mod', matrix=dish)
    rad = lambda c: math.hypot(c.x, c.y)
    # base, core, roof
    b = lathe([(8.8, -1.0), (8.8, 1.1), (8.4, 1.6), (6.2, 1.6)], 32)
    paint(b, 'dark'); paint(b, 'floor', lambda c, n: n.z > 0.7); m.add(b)
    m.add(lathe([(8.9, 0.2), (9.0, 0.35), (9.0, 0.75), (8.9, 0.9)], 32), 'yellow')
    b = lathe([(6.2, 1.5), (6.2, 9.0)], 32)
    paint(b, 'mgrey'); paint(b, 'glass', lambda c, n: 4.2 < c.z < 7.4); m.add(b)
    b = lathe([(6.0, 8.5), (8.5, 8.5), (8.8, 8.8), (8.8, 9.2), (8.8, 9.5), (8.8, 11.4), (8.2, 12.3), (6.4, 13.0), (2.4, 13.0), (0, 13.0)], 32)
    paint(b, 'team'); paint(b, 'lgrey', lambda c, n: c.z < 8.7)
    paint(b, 'glow', lambda c, n: 9.15 < c.z < 9.4 and rad(c) > 8.7)
    paint(b, 'white', lambda c, n: rad(c) < 6.4 and c.z > 12.9)
    m.add(b)
    m.add(lathe([(8.9, 10.2), (9.0, 10.35), (9.0, 10.85), (8.9, 11.0)], 32), 'white')
    for k in range(6):
        a = math.radians(30 + 60 * k)
        ca, sa = math.cos(a), math.sin(a)
        m.add(box(1.5, 2.2, 7.4, 0.45, 3, at=(7.7 * ca, 7.7 * sa, 5.1), rot=(0, 0, math.degrees(a))), 'white')
        m.add(box(0.4, 0.8, 3.0, 0.12, at=(8.45 * ca, 8.45 * sa, 5.4), rot=(0, 0, math.degrees(a))), 'team')
        # lit windows between the pillars (not at the power slot, angle 0)
        a2 = math.radians(60 * k)
        if k:
            m.add(box(0.3, 3.4, 0.5, 0.1, at=(6.2 * math.cos(a2), 6.2 * math.sin(a2), 6.6), rot=(0, 0, math.degrees(a2))), 'glow')
            m.add(box(0.5, 4.2, 1.3, 0.2, at=(6.2 * math.cos(a2), 6.2 * math.sin(a2), 2.6), rot=(0, 0, math.degrees(a2))), 'vent')
    # power cell slot: the cell stands at (7.5, 0, 3)
    m.add(box(2.6, 3.0, 1.5, 0.3, at=(7.45, 0, 2.2)), 'steel')
    m.add(lathe([(1.25, 2.9), (1.25, 3.02), (1.05, 3.02), (0, 3.02)], 16, at=(7.5, 0, 0)), 'glow_g')
    m.add(box(0.5, 3.2, 0.5, 0.15, at=(6.3, 0, 7.6)), 'glow_g')
    m.add(lathe([(5.3, 12.95), (5.3, 13.08), (4.7, 13.08), (4.7, 12.95)], 32), 'team')
    for k in range(4):
        a = math.radians(45 + 90 * k)
        m.add(box(1.5, 0.5, 0.16, 0.05, 1, at=(3.5 * math.cos(a), 3.5 * math.sin(a), 13.03), rot=(0, 0, math.degrees(a))), 'lgrey')
    # roof kit: mast collar, vents, small dome
    m.add(lathe([(2.3, 12.9), (2.3, 13.4), (1.7, 13.9), (1.0, 13.9)], 20), 'lgrey')
    m.add(box(2.6, 2.0, 1.2, 0.35, at=(-4.6, 2.6, 13.1)), 'lgrey')
    m.add(box(2.2, 2.1, 0.6, 0.1, at=(-4.6, 2.6, 13.15)), 'vent')
    m.add(lathe([(1.7, 12.6), (1.7, 13.3), (1.2, 14.1), (0, 14.4)], 16, at=(-3.2, -4.2, 0)), 'white')
    m.add(cyl(0.1, 3.0, 6, at=(4.4, -3.6, 14.0)), 'steel')
    m.add(box(0.36, 0.36, 0.36, 0.12, at=(4.4, -3.6, 15.6)), 'red')

    # mast (part 1): local z 0..6
    o = Vector((60.0, 0.0, 33.0))
    m.add(lathe([(0.85, 0.0), (0.85, 0.5), (0.55, 0.9), (0.5, 3.2)], 12, at=o), 'steel', part=1)
    for s in (1, -1):
        m.add(box(1.1, 0.3, 3.2, 0.12, at=o + Vector((0, s * 0.85, 3.6))), 'lgrey', part=1)
    m.add(box(1.2, 1.9, 0.6, 0.2, at=o + Vector((0, 0, 2.3))), 'lgrey', part=1)
    m.add(cyl(0.32, 2.1, 10, axis='y', at=o + Vector((0, 0, 4.0))), 'dark', part=1)

    # dish (part 2): local, opening towards +x, radius 3.64
    def put(b, mat):
        bmesh.ops.transform(b, matrix=dish, verts=b.verts)
        m.add(b, mat, part=2)
    b = lathe([(0, -0.7), (1.5, -0.5), (2.8, 0.25), (3.55, 1.35), (3.64, 1.6), (3.45, 1.6), (2.65, 0.6), (1.4, -0.1), (0, -0.3)], 24, axis='x')
    paint(b, 'white'); paint(b, 'lgrey', lambda c, n: n.x > 0.15)
    paint(b, 'team', lambda c, n: math.hypot(c.y, c.z) > 3.3 and n.x < 0.5)
    put(b, None)
    put(pipe([(0, 0, 0), (5.4, 0, 0)], 0.12, 6), 'steel')
    for k in range(3):
        a = math.radians(90 + 120 * k)
        put(pipe([(0.9, 2.9 * math.cos(a), 2.9 * math.sin(a)), (5.3, 0.1 * math.cos(a), 0.1 * math.sin(a))], 0.07, 5), 'steel')
    put(lathe([(0.45, 5.2), (0.45, 5.9), (0.3, 6.1), (0, 6.1)], 10, axis='x'), 'orange')
    put(box(2.0, 1.5, 1.5, 0.35, at=(-1.7, 0, 0)), 'team')
    put(box(1.2, 1.7, 0.9, 0.2, at=(-2.6, 0, 0)), 'dark')
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
