"""BotFactory: an arched hangar (factory1.mod) + the door slat (factory2.mod, 18 instances placed by the engine).
blender -b --python factory.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *


def arch(hw, top, r, ihw, itop, ir=1.0, seg=7):
    """U-shaped cross-section (y,z): outer half-width hw / height top, opening ihw x itop."""
    outer = fillet([(hw, -1.0), (hw, top), (-hw, top), (-hw, -1.0)], [0, r, r, 0], seg)
    inner = fillet([(-ihw, -1.0), (-ihw, itop), (ihw, itop), (ihw, -1.0)], [0, ir, ir, 0], 3)
    return outer + inner


def build(out, bake=True):
    m = Model('factory', 62, 1024, ao_dist=7.0, grid=(4.0, 0, 3.6))
    m.part(0, 'factory1.mod')
    m.part(1, 'factory2.mod', (60.0, 0.0, 30.0))

    inside = lambda c, n: abs(c.y) < 10.35 and c.z < 17.45 and abs(n.x) < 0.5
    # hull
    b = prism(arch(13.6, 19.6, 6.5, 10.2, 17.3), 22.5, 'x', r=0.25, at=(-1.25, 0, 0))
    paint(b, 'team'); paint(b, 'mgrey', inside)
    m.add(b)
    # back wall (rounded, slightly proud) with a service hatch
    b = prism(fillet([(13.0, -1.0), (13.0, 19.0), (-13.0, 19.0), (-13.0, -1.0)], [0, 6.2, 6.2, 0], 7), 2.0, 'x', r=0.5, seg=3, at=(-12.9, 0, 0))
    paint(b, 'team_dk'); paint(b, 'mgrey', lambda c, n: n.x > 0.5)
    m.add(b)
    m.add(box(0.5, 7.0, 8.0, 0.2, at=(-14.0, 3.0, 5.0)), 'lgrey')
    m.add(box(0.4, 5.6, 2.4, 0.1, at=(-14.2, 3.0, 6.6)), 'vent')
    m.add(box(0.5, 2.6, 1.0, 0.15, at=(-14.15, 3.0, 2.6)), 'yellow')
    # portal frame at the front and two ribs
    for x, d, grow, mat in ((11.9, 2.2, 0.75, 'white'), (2.5, 1.3, 0.45, 'white'), (-6.5, 1.3, 0.45, 'white')):
        b = prism(arch(13.6 + grow, 19.6 + grow, 6.5 + grow, 10.0, 17.1), d, 'x', r=0.3, at=(x, 0, 0))
        paint(b, mat)
        if x > 10:
            paint(b, 'lgrey', inside)
        m.add(b)
    # plinth along the sides, feet at the door
    for s in (1, -1):
        m.add(box(22.0, 1.5, 2.6, 0.45, at=(-1.2, s * 14.05, 0.3)), 'dark')
        m.add(box(2.6, 4.6, 4.0, 0.5, 3, at=(11.8, s * 12.5, 1.0)), 'dark')
        hazard(m, 'x', min(s * 10.2, s * 14.8), max(s * 10.2, s * 14.8), 2.9, 3.5, 13.12, 5)
        # door-side status lights
        m.add(box(0.3, 0.7, 2.6, 0.12, at=(13.0, s * 11.9, 9.0)), 'glow_o')
        m.add(box(0.25, 1.3, 3.4, 0.12, at=(12.95, s * 11.9, 9.0)), 'black')
        # two-tone hull: dark wainscot and a white band
        m.add(box(8.2, 0.24, 3.0, 0.08, 1, at=(-10.6 + 4.1 + 4.75, s * 13.62, 3.3)), 'team_dk')
        m.add(box(3.6, 0.24, 3.0, 0.08, 1, at=(-9.3, s * 13.62, 3.3)), 'team_dk')
        m.add(box(8.0, 0.24, 0.7, 0.08, 1, at=(-1.75, s * 13.62, 12.3)), 'white')
        m.add(box(3.4, 0.24, 0.7, 0.08, 1, at=(-9.3, s * 13.62, 12.3)), 'white')
        # side vents + pipe run
        m.add(box(6.4, 0.5, 4.2, 0.2, at=(-2.0, s * 13.75, 8.4)), 'lgrey')
        m.add(box(5.6, 0.5, 3.4, 0.1, at=(-2.0, s * 13.9, 8.4)), 'vent')
        m.add(pipe([(7.5, s * 14.0, 1.2), (7.5, s * 14.1, 11.5), (7.5, s * 11.0, 17.6), (7.5, s * 6.0, 20.0)], 0.32, 8, bend=2.0), 'steel')
        m.add(pipe([(8.5, s * 14.0, 1.2), (8.5, s * 14.1, 11.5), (8.5, s * 11.0, 17.6), (8.5, s * 6.0, 20.0)], 0.22, 8, bend=2.0), 'copper')
        m.add(box(2.2, 1.0, 1.6, 0.25, at=(8.0, s * 14.1, 1.6)), 'mgrey')
        # roof fans
        m.add(lathe([(1.9, 19.3), (1.9, 20.3), (1.6, 20.55), (1.25, 20.55), (1.25, 20.2), (0, 20.2)], 20, at=(-2.0, s * 5.5, 0)), 'lgrey')
        m.add(cyl(1.2, 0.1, 12, at=(-2.0, s * 5.5, 20.26)), 'vent')
    # floor
    b = box(23.0, 20.6, 1.1, 0.0, at=(1.5, 0, -0.5))
    m.add(b, 'floor')
    hazard(m, 'z', -10.1, 10.1, 12.4, 13.3, 0.06, 20, swap=True)
    # roof spine with louvers and a light bar above the door
    b = box(15.0, 6.0, 2.2, 0.5, 3, at=(1.5, 0, 20.3))
    paint(b, 'lgrey'); paint(b, 'vent', lambda c, n: abs(n.y) > 0.9)
    m.add(b)
    m.add(box(12.0, 3.2, 0.5, 0.2, at=(1.5, 0, 21.5)), 'team')
    m.add(box(0.5, 7.0, 0.8, 0.2, at=(12.95, 0, 18.75)), 'black')
    m.add(box(0.4, 6.2, 0.4, 0.12, at=(13.1, 0, 18.75)), 'glow')
    # chimney (the engine's smoke starts at (-12, 20, -4) engine = (-12, -4, 20) here)
    b = lathe([(2.2, 19.2), (2.2, 20.4), (1.75, 20.9), (1.75, 23.1), (2.0, 23.3), (2.0, 23.9), (1.5, 23.9), (1.5, 21.5), (0, 21.5)], 20, at=(-11.0, -4.0, 0))
    paint(b, 'lgrey'); paint(b, 'black', lambda c, n: (c.x + 11.0) ** 2 + (c.y + 4.0) ** 2 < 1.52 ** 2 and c.z > 21.0)
    paint(b, 'orange', lambda c, n: 23.2 < c.z < 24.0 and n.z < 0.5 and (c.x + 11.0) ** 2 + (c.y + 4.0) ** 2 > 1.9 ** 2)
    m.add(b)
    # antenna mast
    m.add(cyl(0.14, 5.0, 6, at=(-11.0, 6.0, 22.0)), 'steel')
    m.add(box(0.5, 0.5, 0.5, 0.2, at=(-11.0, 6.0, 24.6)), 'red')
    m.add(box(1.6, 1.6, 1.0, 0.3, at=(-11.0, 6.0, 19.9)), 'mgrey')

    # door slat: engine local x +-0.3, y +-1, z -10..0  ->  here x +-0.3, y -10..0, z +-1
    o = Vector((60.0, 0.0, 30.0))
    b = box(0.5, 10.0, 1.9, 0.14, at=o + Vector((0, -5.0, 0)))
    paint(b, 'steel'); paint(b, 'yellow', lambda c, n: c.y < -8.6)
    m.add(b, part=1)
    m.add(box(0.7, 6.0, 0.5, 0.1, at=o + Vector((0, -4.6, 0))), 'team', part=1)
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
