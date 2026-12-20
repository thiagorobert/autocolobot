"""Derrick: four-legged tower with the machine house (derrick1.mod) and the drill (derrick2.mod, part 1:
slides down 16 m and turns about the vertical). The ore comes out at (7,0,0).
blender -b --python derrick.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *


def build(out, bake=True):
    m = Model('derrick', 67, 1024, ao_dist=3.5, grid=(0, 0, 3.2))
    m.part(0, 'derrick1.mod')
    m.part(1, 'derrick2.mod')
    # legs, feet, braces
    for sx in (1, -1):
        for sy in (1, -1):
            m.add(pipe([(sx * 4.1, sy * 4.1, -0.7), (sx * 4.1, sy * 4.1, 0.6), (sx * 2.7, sy * 2.7, 13.2), (sx * 2.7, sy * 2.7, 14.6)], 0.5, 10, bend=0.8), 'lgrey')
            m.add(lathe([(1.0, -0.7), (1.0, 0.25), (0.75, 0.5), (0, 0.5)], 12, at=(sx * 4.1, sy * 4.1, 0)), 'dark')
    for z, r in ((4.6, 3.62), (9.4, 3.1)):
        for k in range(4):
            c = [(r, r), (-r, r), (-r, -r), (r, -r), (r, r)]
            m.add(pipe([(c[k][0], c[k][1], z), (c[k + 1][0], c[k + 1][1], z)], 0.22, 8), 'steel')
    for k in range(4):
        c = [(1, 1), (-1, 1), (-1, -1), (1, -1), (1, 1)]
        m.add(pipe([(c[k][0] * 3.62, c[k][1] * 3.62, 4.6), (c[k + 1][0] * 3.1, c[k + 1][1] * 3.1, 9.4)], 0.16, 6), 'steel')
    for k in range(4):
        c = [(1, 1), (-1, 1), (-1, -1), (1, -1), (1, 1)]
        m.add(pipe([(c[k + 1][0] * 3.62, c[k + 1][1] * 3.62, 4.6), (c[k][0] * 3.1, c[k][1] * 3.1, 9.4)], 0.16, 6), 'steel')
        m.add(pipe([(c[k][0] * 1.25, c[k][1] * 1.25, 0.6), (c[k][0] * 1.25, c[k][1] * 1.25, 13.6)], 0.13, 6), 'mgrey')
    for z in (4.6, 9.4):
        m.add(lathe([(1.25, z - 0.2), (1.5, z - 0.2), (1.5, z + 0.2), (1.25, z + 0.2)], 12), 'yellow')
    # collar on the ground
    b = lathe([(2.7, -0.7), (2.7, 0.35), (2.3, 0.75), (1.4, 0.75), (1.4, 0.3), (0, 0.3)], 20)
    paint(b, 'dark'); paint(b, 'yellow', lambda c, n: n.z > 0.5 and math.hypot(c.x, c.y) > 1.5); m.add(b)
    # machine house
    b = box(7.4, 7.4, 6.4, 1.3, 4, at=(0, 0, 17.3))
    paint(b, 'team'); m.add(b)
    m.add(box(7.7, 7.7, 0.8, 0.25, at=(0, 0, 16.2)), 'white')
    for s_ in (1, -1):
        hazard(m, 'y', -3.2, 3.2, 14.75, 15.35, s_ * 3.72, 6)
    m.add(lathe([(2.0, 13.4), (2.4, 13.8), (2.4, 14.4)], 16), 'dark')
    for s in (1, -1):
        m.add(box(3.6, 0.5, 1.8, 0.15, at=(-0.4, s * 3.6, 18.3)), 'vent')
        m.add(box(0.5, 0.5, 1.4, 0.12, at=(3.6, s * 2.4, 18.4)), 'glow_o')
    m.add(box(0.5, 3.6, 1.8, 0.15, at=(-3.6, 0, 18.3)), 'vent')
    # chute towards +x
    b = box(5.0, 3.4, 3.2, 0.9, 3, at=(6.0, 0, 16.6))
    paint(b, 'white'); m.add(b)
    m.add(box(1.8, 2.4, 1.4, 0.3, at=(7.3, 0, 14.6)), 'dark')
    m.add(box(1.6, 3.5, 0.6, 0.15, at=(7.4, 0, 17.2)), 'yellow')
    # motor on the roof
    b = lathe([(2.9, 20.2), (2.9, 20.9), (2.5, 21.3), (2.5, 22.9), (2.1, 23.5), (1.7, 23.5), (1.7, 24.3), (1.35, 24.7), (0, 24.7)], 20)
    paint(b, 'lgrey'); paint(b, 'orange', lambda c, n: c.z > 23.5); m.add(b)
    for k in range(8):
        a = math.radians(45 * k + 22.5)
        m.add(box(0.5, 0.35, 1.5, 0.1, at=(2.55 * math.cos(a), 2.55 * math.sin(a), 22.1), rot=(0, 0, math.degrees(a))), 'mgrey')
    m.add(pipe([(-2.2, 2.2, 20.4), (-3.2, 3.2, 20.9), (-3.4, 3.4, 15.0), (-3.0, 3.0, 13.5)], 0.25, 8, bend=0.7), 'copper')
    m.add(cyl(0.1, 3.0, 6, at=(2.6, -2.6, 21.8)), 'steel')
    m.add(box(0.36, 0.36, 0.36, 0.12, at=(2.6, -2.6, 23.4)), 'red')

    # drill (part 1): tip at z 6.1, top at 29.7
    b = lathe([(0, 6.1), (0.55, 7.0), (1.05, 8.3), (0.8, 8.7), (0.8, 27.4), (1.5, 27.7), (1.5, 29.2), (1.1, 29.7), (0, 29.7)], 12)
    paint(b, 'steel'); paint(b, 'copper', lambda c, n: c.z < 8.6); paint(b, 'yellow', lambda c, n: c.z > 27.5)
    m.add(b, part=1)
    for k in range(13):
        a = math.radians(70 * k)
        m.add(box(0.5, 0.5, 0.9, 0.12, at=(0.8 * math.cos(a), 0.8 * math.sin(a), 9.4 + 1.35 * k), rot=(0, 0, math.degrees(a))), 'dark', part=1)
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
