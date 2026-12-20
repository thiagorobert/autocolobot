"""Small items: Titanium cube (metal.mod), TitaniumOre (stone.mod), PowerCell (power.mod, the stock energy gauge
triangles kept between new caps). blender -b --python items.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *
from mathutils import noise


def build(out, bake=True):
    m = Model('items', 69, 512, ao_dist=1.2, grid=(0, 0, 0))
    V = Vector
    O1, O2 = V((10, 0, 0)), V((20, 0, 0))
    m.part(0, 'metal.mod'); m.part(1, 'stone.mod', O1); m.part(2, 'power.mod', O2)
    m.extra.append(('power.mod', stock_special('power.mod')))
    # titanium: a rounded ingot block with inset plates
    m.add(box(2.0, 2.0, 2.0, 0.22, 3, at=(0, 0, 1.0)), 'steel')
    for ax in range(3):
        for s in (1, -1):
            c = [0, 0, 1.0]; c[ax] += s * 0.97
            d = [1.25, 1.25, 1.25]; d[ax] = 0.1
            m.add(box(*d, 0.03, 1, at=c), 'lgrey')
    for sx in (1, -1):
        for sy in (1, -1):
            m.add(box(0.3, 0.3, 2.04, 0.08, 1, at=(sx * 0.86, sy * 0.86, 1.0)), 'mgrey')
    # ore: a lumpy rock
    b = bmesh.new()
    bmesh.ops.create_icosphere(b, subdivisions=3, radius=1.12)
    for v in b.verts:
        v.co *= 1.0 + 0.22 * noise.noise(v.co * 1.4 + V((3.1, 1.7, 0.4)))
        v.co.z = v.co.z * 0.9 + 0.98
    xf(b, O1); paint(b, 'copper'); paint(b, 'mgrey', lambda c, n: noise.noise(c * 2.3) > 0.22); m.add(b, part=1)
    # power cell: caps around the stock gauge
    b = lathe([(0.9, 0.0), (1.07, 0.06), (1.07, 0.3), (1.0, 0.36)], 16, at=O2)
    paint(b, 'dark'); m.add(b, part=2)
    b = lathe([(1.0, 1.64), (1.07, 1.7), (1.07, 1.92), (0.9, 2.0), (0.5, 2.0), (0.42, 1.9), (0, 1.9)], 16, at=O2)
    paint(b, 'dark'); paint(b, 'steel', lambda c, n: n.z > 0.5); paint(b, 'glow_g', lambda c, n: math.hypot(c.x - O2.x, c.y) < 0.42); m.add(b, part=2)
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
