"""PowerStation (station.mod, one part): the charging pad at the origin and the accumulator tower at x=-15
with the stock energy gauge (octagon r=3, z 4..10).
blender -b --python station.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *


def build(out, bake=True):
    m = Model('station', 65, 1024, ao_dist=4.0, grid=(3.0, 3.0, 0))
    m.part(0, 'station.mod')
    m.extra.append(('station.mod', stock_special('station.mod')))
    pad(m, ring='team', centre='glow_g')
    x = -14.96
    # tower base
    m.add(box(8.0, 8.0, 4.6, 1.1, 3, at=(x, 0, 1.7)), 'team')
    m.add(box(8.5, 8.5, 1.5, 0.4, at=(x, 0, -0.25)), 'dark')
    gauge_cage(m, x, 4.0, 10.0)
    m.add(box(8.3, 8.3, 0.6, 0.15, 1, at=(x, 0, 3.3)), 'white')
    hazard(m, 'x', -3.4, 3.4, 0.3, 1.0, x + 4.27, 6, t=0.1)
    # cap
    b = lathe([(3.7, 10.5), (3.5, 11.1), (2.6, 11.8), (1.2, 12.1), (0, 12.1)], 24, at=(x, 0, 0))
    paint(b, 'white'); m.add(b)
    m.add(lathe([(1.0, 12.0), (1.0, 12.5), (0.7, 12.8), (0, 12.8)], 12, at=(x, 0, 0)), 'glow_g')
    m.add(cyl(0.12, 3.4, 6, at=(x - 2.0, 1.2, 13.0)), 'steel')
    m.add(box(0.4, 0.4, 0.4, 0.15, at=(x - 2.0, 1.2, 14.8)), 'red')
    # conduit to the pad
    m.add(box(4.6, 3.4, 1.7, 0.5, at=(-9.6, 0, 0.1)), 'dark')
    m.add(box(3.4, 1.6, 0.4, 0.15, at=(-9.9, 0, 0.95)), 'yellow')
    for s in (1, -1):
        m.add(pipe([(x + 3.9, s * 2.4, 2.6), (-8.9, s * 2.4, 2.6), (-8.2, s * 2.4, 0.2)], 0.38, 8, bend=1.0), 'steel')
        m.add(pipe([(x + 3.9, s * 3.2, 1.6), (-9.6, s * 3.2, 1.6), (-9.0, s * 3.2, -0.2)], 0.24, 8, bend=0.8), 'copper')
        m.add(box(4.6, 0.5, 2.6, 0.2, at=(x, s * 3.95, 1.9)), 'lgrey')
        m.add(box(4.0, 0.5, 2.0, 0.1, at=(x, s * 4.1, 1.9)), 'vent')
        m.add(box(0.5, 0.7, 1.8, 0.12, at=(x + 4.0, s * 1.1, 2.6)), 'glow_g')
    m.add(box(0.5, 4.4, 2.6, 0.2, at=(x - 3.95, 0, 1.9)), 'lgrey')
    m.add(box(0.5, 3.8, 2.0, 0.1, at=(x - 4.1, 0, 1.9)), 'vent')
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
