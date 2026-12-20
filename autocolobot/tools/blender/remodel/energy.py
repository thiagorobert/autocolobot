"""PowerPlant (energy.mod, one part): base, the stock energy gauge in a cage, insulator neck, head over the
pedestal where the metal cube turns into a power cell (cargo at (0,3,0)).
blender -b --python energy.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *


def build(out, bake=True):
    m = Model('energy', 64, 1024, ao_dist=4.0, grid=(3.0, 0, 0))
    m.part(0, 'energy.mod')
    m.extra.append(('energy.mod', stock_special('energy.mod')))
    # base
    m.add(box(12.0, 7.0, 3.6, 0.9, 3, at=(-4.6, 0, 1.2)), 'team')
    m.add(box(12.4, 7.4, 1.4, 0.4, at=(-4.6, 0, -0.3)), 'dark')
    m.add(box(4.2, 7.3, 0.6, 0.15, at=(-0.6, 0, 1.6)), 'yellow')
    # pedestal (the cube stands at z = 3)
    b = lathe([(1.9, 2.7), (1.9, 2.98), (1.7, 3.06), (1.3, 3.06), (1.1, 3.06), (0, 3.06)], 20)
    paint(b, 'steel'); paint(b, 'glow_g', lambda c, n: 1.1 < math.hypot(c.x, c.y) < 1.3); m.add(b)
    # gauge cage (stock gauge: octagon r=3 at x=-7, z 3..9)
    gauge_cage(m, -7.0, 3.0, 9.0)
    # insulator neck
    m.add(lathe([(2.6, 9.4), (2.2, 10.0), (1.5, 10.2), (1.5, 13.6)], 20, at=(-7.0, 0, 0)), 'mgrey')
    for z in (10.6, 11.5, 12.4):
        m.add(lathe([(1.5, z - 0.3), (2.3, z - 0.12), (2.3, z + 0.12), (1.5, z + 0.3)], 20, at=(-7.0, 0, 0)), 'white')
    # head
    b = box(11.4, 6.2, 4.4, 1.5, 4, at=(-2.6, 0, 15.6))
    paint(b, 'team'); paint(b, 'white', lambda c, n: c.z < 14.6 and n.z < -0.3); m.add(b)
    m.add(box(7.0, 6.5, 0.7, 0.2, at=(-2.6, 0, 15.6)), 'white')
    for s in (1, -1):
        hazard(m, 'y', -0.6, 2.6, 13.75, 14.3, s * 3.12, 4, t=0.1)
        m.add(box(2.4, 0.3, 0.5, 0.1, 1, at=(-0.2, s * 3.15, 16.7)), 'glow_g')
    hazard(m, 'x', -3.4, 3.4, 0.2, 0.9, -10.62, 6, t=0.1)
    for k in range(5):
        m.add(box(0.35, 4.2, 1.0, 0.1, at=(-6.2 + k * 0.8, 0, 18.0)), 'lgrey')
    m.add(box(4.6, 4.6, 0.5, 0.2, at=(-4.6, 0, 17.7)), 'mgrey')
    m.add(box(3.2, 3.0, 0.5, 0.2, at=(0.6, 0, 17.75)), 'team_dk')
    m.add(box(0.4, 3.4, 1.0, 0.15, at=(3.05, 0, 16.0)), 'black')
    m.add(box(0.4, 2.8, 0.5, 0.1, at=(3.15, 0, 16.0)), 'glow_g')
    # emitter under the head, above the pedestal
    b = lathe([(0, 11.4), (0.35, 11.4), (0.9, 12.3), (1.7, 12.8), (1.9, 13.6)], 20)
    paint(b, 'steel'); paint(b, 'glow_g', lambda c, n: c.z < 11.9); m.add(b)
    for z in (12.55, 13.2):
        m.add(lathe([(1.2 + (z - 12.3) * 0.9, z - 0.12), (1.75 + (z - 12.3) * 0.5, z), (1.2 + (z - 12.3) * 0.9, z + 0.12)], 20), 'copper')
    for s in (1, -1):
        m.add(box(4.0, 0.4, 1.6, 0.15, at=(-4.8, s * 3.1, 15.6)), 'vent')
        m.add(pipe([(-9.9, s * 2.0, 2.6), (-10.6, s * 2.0, 6.0), (-10.4, s * 2.0, 10.5), (-8.0, s * 1.6, 14.0)], 0.26, 8, bend=1.5), 'copper')
        m.add(box(3.0, 0.4, 1.4, 0.15, at=(-4.0, s * 3.45, 1.9)), 'vent')
        m.add(box(0.5, 0.5, 1.2, 0.12, at=(1.2, s * 2.6, 2.4)), 'glow_g')
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
