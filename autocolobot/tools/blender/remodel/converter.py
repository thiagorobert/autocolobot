"""Converter: pad + tower + arm (convert1.mod), the press head (convert2.mod, part 1 at (0,14,0), spins about the
vertical) and one cover (convert3.mod: parts 2 and 3, hinged at (0,11.5,0), swung open -63 degrees at rest).
blender -b --python converter.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *


def half_ring(rx, ry, t, n=14):
    out = [(rx * math.cos(math.pi * k / n), ry * math.sin(math.pi * k / n)) for k in range(n + 1)]
    inn = [((rx - t) * math.cos(math.pi * k / n), (ry - t) * math.sin(math.pi * k / n)) for k in range(n, -1, -1)]
    return out + inn


def build(out, bake=True):
    m = Model('converter', 63, 1024, ao_dist=5.0, grid=(3.2, 3.6, 3.0))
    m.part(0, 'convert1.mod')
    m.part(1, 'convert2.mod', (0.0, 0.0, 14.0))
    far = Vector((60.0, 0.0, 30.0))
    m.part(2, 'convert3.mod', far)

    # pad (the engine levels the terrain to +1 inside r=7 and ramps down to r=9)
    rad = lambda c: math.hypot(c.x, c.y)
    b = lathe([(9.3, -1.0), (9.3, -0.15), (9.0, 0.05), (7.3, 0.95), (7.0, 1.0), (6.2, 1.0), (3.5, 1.0), (3.1, 1.0), (0, 1.0)], 32)
    paint(b, 'floor')
    paint(b, 'dark', lambda c, n: rad(c) > 8.9)
    paint(b, 'mgrey', lambda c, n: 7.0 < rad(c) <= 8.9)
    paint(b, 'yellow', lambda c, n: 6.2 < rad(c) < 7.0)
    paint(b, 'black', lambda c, n: 6.2 < rad(c) < 7.0 and int(math.floor(math.atan2(c.y, c.x) / (2 * math.pi / 32) + 64)) % 2 == 0)
    paint(b, 'glow_o', lambda c, n: 3.1 < rad(c) < 3.5)
    paint(b, 'dark', lambda c, n: rad(c) < 3.1)
    m.add(b)
    # tower: body, column, arm
    b = box(7.6, 15.6, 8.4, 1.3, 3, at=(-10.2, 0, 3.2))
    paint(b, 'team'); m.add(b)
    m.add(box(8.0, 16.0, 1.6, 0.5, at=(-10.2, 0, -0.2)), 'dark')
    m.add(box(6.2, 9.0, 8.6, 1.0, 3, at=(-10.4, 0, 10.6)), 'white')
    b = box(15.4, 4.6, 3.2, 1.0, 3, at=(-5.0, 0, 15.0))
    paint(b, 'team'); m.add(b)
    m.add(lathe([(2.9, 12.9), (3.1, 13.2), (3.1, 16.6), (2.7, 17.1), (0, 17.1)], 24), 'lgrey')
    m.add(lathe([(1.5, 17.0), (1.5, 17.5), (1.2, 17.8), (0, 17.8)], 16), 'orange')
    m.add(cyl(0.9, 1.4, 12, at=(0, 0, 13.4)), 'steel')
    for s in (1, -1):
        # vents and a light on the tower's sides
        m.add(box(4.6, 0.5, 3.6, 0.2, at=(-10.2, s * 7.65, 4.2)), 'lgrey')
        m.add(box(4.0, 0.5, 3.0, 0.1, at=(-10.2, s * 7.8, 4.2)), 'vent')
        m.add(box(0.4, 0.8, 2.2, 0.12, at=(-6.35, s * 5.6, 4.6)), 'glow_o')
        m.add(box(0.3, 1.4, 2.9, 0.12, at=(-6.4, s * 5.6, 4.6)), 'black')
        # pipes from the column down into the base
        m.add(pipe([(-9.0, s * 4.3, 12.5), (-9.0, s * 6.3, 12.5), (-9.0, s * 6.3, 7.2)], 0.4, 8, bend=1.0), 'steel')
        m.add(pipe([(-11.5, s * 4.3, 11.0), (-11.5, s * 5.6, 11.0), (-11.5, s * 5.6, 7.2)], 0.28, 8, bend=0.8), 'copper')
        # buttress between tower and pad
        m.add(box(3.2, 2.0, 2.6, 0.5, at=(-6.6, s * 5.2, 0.4)), 'dark')
        m.add(box(4.0, 0.4, 0.7, 0.15, at=(-5.0, s * 2.45, 15.0)), 'white')
    # front of the tower: control window + stripe
    m.add(box(0.5, 5.0, 1.6, 0.2, at=(-7.25, 0, 11.6)), 'black')
    m.add(box(0.4, 4.4, 1.0, 0.12, at=(-7.15, 0, 11.6)), 'glow')
    m.add(box(0.4, 9.0, 0.7, 0.15, at=(-6.38, 0, 1.6)), 'yellow')
    # rear: exhaust stack and hatch
    m.add(lathe([(1.5, 14.6), (1.5, 15.4), (1.1, 15.8), (1.1, 18.2), (1.3, 18.4), (1.3, 18.8), (0.9, 18.8), (0.9, 17.5), (0, 17.5)], 16, at=(-11.6, 2.4, 0)), 'lgrey')
    m.add(box(0.5, 5.0, 4.6, 0.2, at=(-14.0, 0, 3.4)), 'lgrey')
    m.add(box(0.4, 4.0, 1.8, 0.1, at=(-14.15, 0, 4.4)), 'vent')

    # press head: local z -3..0, r <= 4
    b = lathe([(0, -3.0), (1.7, -3.0), (2.0, -2.7), (2.0, -1.5), (3.6, -1.2), (4.0, -0.9), (4.0, -0.3), (3.6, 0.0), (0, 0.0)], 24, at=(0, 0, 14.0))
    paint(b, 'steel')
    paint(b, 'orange', lambda c, n: c.z < 14.0 - 2.6)
    paint(b, 'dark', lambda c, n: 14.0 - 1.5 < c.z < 14.0 - 1.0)
    paint(b, 'team', lambda c, n: c.z > 14.0 - 0.95 and n.z < 0.5)
    m.add(b, part=1)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        m.add(box(0.9, 0.9, 1.0, 0.2, at=(3.0 * math.cos(a), 3.0 * math.sin(a), 14.0 - 1.4)), 'yellow', part=1)

    # cover: local x +-6, y 0..5.2, z -10.5..0.5 (hinge at the origin)
    b = prism(half_ring(6.0, 5.2, 0.45), 6.3, 'z', r=0.12, at=(0, 0, -7.35))
    paint(b, 'team')
    paint(b, 'mgrey', lambda c, n: (c.x / 5.55) ** 2 + (c.y / 4.75) ** 2 < 1.0 + 0.02 and n.z == 0 or c.y < 0.01)
    paint(b, 'yellow', lambda c, n: c.z < -9.5 and (c.x / 5.9) ** 2 + (c.y / 5.1) ** 2 > 0.98)
    xf(b, far); m.add(b, part=2)
    half = [(6.0 * math.cos(math.pi * k / 14), 5.2 * math.sin(math.pi * k / 14)) for k in range(15)]
    b = prism(half, 0.5, 'z', r=0.15, at=(0, 0, -4.2))
    paint(b, 'team'); paint(b, 'mgrey', lambda c, n: n.z < -0.5)
    xf(b, far); m.add(b, part=2)
    b = prism([(0.0, 0.5), (1.1, 0.5), (4.6, -4.0), (0.0, -4.0)], 2.2, 'x', r=0.25)
    xf(b, far); m.add(b, 'white', part=2)
    b = cyl(0.55, 2.8, 12, axis='x', at=(0, 0.5, 0.0)); xf(b, far); m.add(b, 'steel', part=2)
    b = box(3.0, 0.3, 1.3, 0.1, at=(0, 5.15, -6.2)); xf(b, far); m.add(b, 'black', part=2)
    b = box(2.4, 0.3, 0.7, 0.1, at=(0, 5.25, -6.2)); xf(b, far); m.add(b, 'glow_o', part=2)
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
