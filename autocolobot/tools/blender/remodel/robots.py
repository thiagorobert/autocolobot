"""The duel's robots, one light map for all parts: wheeled / tracked / winged bodies (lem1w, lem1t, lem1f), the wheel
(lem2w), the tracks (lem2t, lem3t: new sides around the stock animated tread band), the flyer's foot (lem2f), the
cannon (canon) and the grabber's arm (lem2..lem6). Pivots as in motionvehicle.cpp; the power cell stands at (-3.2,3,0).
blender -b --python robots.py -- <out dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *

TRACK = [(-3.93, -0.64), (-4.01, -0.97), (-3.95, -1.33), (-3.76, -1.66), (-3.44, -1.9), (-3.0, -2.0), (3.0, -2.0), (3.58, -1.84),
         (3.91, -1.43), (3.99, -0.92), (3.84, -0.43), (3.46, -0.11), (-1.69, 1.95), (-1.96, 2.0), (-2.24, 1.97), (-2.5, 1.86),
         (-2.72, 1.69), (-2.88, 1.47)]   # the stock tread band's outline (x, height), track-local


def build(out, bake=True):
    m = Model('robots', 68, 1024, ao_dist=2.5, grid=(2.1, 0, 0))
    V = Vector
    OW, OT, OF = V((0, 0, 0)), V((0, 30, 0)), V((0, 60, 0))
    m.part(0, 'lem1w.mod', OW)
    m.part(1, 'lem1t.mod', OT)
    m.part(2, 'lem1f.mod', OF)
    PW = V((0, 90, 20)); m.part(3, 'lem2w.mod', PW)
    PTR, PTL = OT + V((0, -3, 2)), OT + V((0, 3, 2))
    m.part(4, 'lem2t.mod', PTR); m.part(5, 'lem3t.mod', PTL)
    PF = OF + V((1.7, 0, 3)); m.part(6, 'lem2f.mod', PF)
    PC = V((42, 0, 20)); m.part(7, 'canon.mod', PC)
    PA = [V((42, 30 + 12 * k, 20)) for k in range(5)]
    for k, n in enumerate(('lem2', 'lem3', 'lem4', 'lem5', 'lem6')):
        m.part(8 + k, n + '.mod', PA[k])
    m.extra.append(('lem2t.mod', stock_special('lem2t.mod')))
    m.extra.append(('lem3t.mod', stock_special('lem3t.mod')))

    def mount(o, part):
        """Turret pedestal with the two cheeks that hold the cannon / the arm at (0, 0, 5.3), and the cell cradle."""
        b = lathe([(1.75, 2.9), (1.75, 4.5), (1.45, 5.2), (0, 5.2)], 14, at=o)
        paint(b, 'lgrey'); paint(b, 'dark', lambda c, n: c.z < 3.5); m.add(b, part=part)
        for s in (1, -1):
            m.add(box(1.5, 0.42, 2.7, 0.2, 1, at=o + V((0, s * 1.82, 4.7))), 'lgrey', part)
            m.add(cyl(0.45, 0.2, 10, axis='y', at=o + V((0, s * 2.08, 5.3))), 'orange', part)
            m.add(box(2.2, 0.35, 0.8, 0.15, 1, at=o + V((-3.2, s * 1.55, 3.3))), 'team_dk', part)
        b = lathe([(1.3, 2.9), (1.3, 3.1), (1.08, 3.1), (1.08, 3.03), (0, 3.03)], 14, at=o + V((-3.2, 0, 0)))
        paint(b, 'steel'); paint(b, 'glow_g', lambda c, n: n.z > 0.5 and math.hypot(c.x - o.x + 3.2, c.y - o.y) > 1.08); m.add(b, part=part)

    def lights(o, part, x, z, hw):
        for s in (1, -1):
            m.add(box(0.25, 0.9, 0.36, 0.0, at=o + V((x, s * hw, z))), 'glow', part)
            m.add(box(0.2, 1.1, 0.5, 0.0, at=o + V((x - 0.06, s * hw, z))), 'black', part)

    # ---- wheeled body
    o = OW
    m.add(box(8.3, 5.6, 1.5, 0.55, 2, at=o + V((-0.2, 0, 2.25))), 'team', 0)
    m.add(box(6.6, 3.6, 1.0, 0.3, at=o + V((-0.4, 0, 1.25))), 'dark', 0)
    b = prism([(0.9, 2.9), (4.0, 2.9), (4.05, 3.3), (2.9, 4.25), (1.3, 4.45), (0.9, 4.25)], 4.4, 'y', r=0.28, seg=2, at=o)
    paint(b, 'team'); m.add(b, part=0)
    m.add(box(1.35, 3.5, 0.12, 0.04, at=o + V((3.52, 0, 3.83)), rot=(0, 41, 0)), 'glass', 0)
    m.add(box(0.7, 5.5, 0.8, 0.25, at=o + V((4.1, 0, 1.85))), 'dark', 0)
    lights(o, 0, 4.12, 3.0, 1.5)
    m.add(box(0.2, 1.7, 0.42, 0.08, at=o + V((4.06, 0, 3.0))), 'vent', 0)
    m.add(box(1.1, 3.0, 0.14, 0.05, at=o + V((2.05, 0, 4.42))), 'white', 0)
    hazard(m, 'x', -2.6, 2.6, 1.6, 2.1, 4.47, 5, t=0.08, part=0)
    for wx in (-3.0, 2.0):
        m.add(cyl(0.28, 6.1, 8, axis='y', at=o + V((wx, 0, 1.0))), 'mgrey', 0)
        arc = [(wx + 1.62 * math.cos(math.radians(a)), 1.0 + 1.62 * math.sin(math.radians(a))) for a in range(0, 181, 30)]
        arc += [(wx + 1.3 * math.cos(math.radians(a)), 1.0 + 1.3 * math.sin(math.radians(a))) for a in range(180, -1, -30)]
        for s in (1, -1):
            b = prism(arc, 1.0, 'y', r=0.1, seg=1, at=o + V((0, s * 3.3, 0)))
            paint(b, 'team'); paint(b, 'dark', lambda c, n: math.hypot(c.x - wx, c.z - 1.0) < 1.35); m.add(b, part=0)
    for s in (1, -1):
        m.add(box(1.5, 0.2, 0.5, 0.08, at=o + V((-0.5, s * 2.82, 2.4))), 'white', 0)
        m.add(box(0.2, 0.7, 0.4, 0.1, at=o + V((-4.36, s * 2.0, 2.45))), 'red', 0)
        m.add(cyl(0.2, 0.7, 8, axis='x', at=o + V((-4.3, s * 1.1, 1.75))), 'steel', 0)
    m.add(box(0.4, 3.8, 1.2, 0.15, at=o + V((-4.3, 0, 3.4))), 'team_dk', 0)
    m.add(cyl(0.05, 2.6, 5, at=o + V((-3.9, 1.9, 4.9))), 'steel', 0)
    mount(o, 0)

    # ---- tracked body
    o = OT
    m.add(box(7.4, 4.5, 2.5, 0.5, 3, at=o + V((0, 0, 1.75))), 'team', 1)
    b = prism([(3.2, 1.2), (4.3, 1.6), (4.3, 2.2), (3.2, 3.0)], 4.3, 'y', r=0.2, at=o)
    paint(b, 'team_dk'); m.add(b, part=1)
    fender = [(-4.1, 4.15), (-4.1, 4.75), (-1.0, 4.85), (1.9, 4.5), (4.05, 3.25), (4.05, 2.85), (1.5, 3.15), (-1.0, 4.15)]
    for s in (1, -1):
        b = prism(fender, 1.9, 'y', r=0.22, seg=3, at=o + V((0, s * 3.15, 0)))
        paint(b, 'team'); m.add(b, part=1)
        m.add(box(2.4, 0.2, 0.4, 0.08, at=o + V((-2.4, s * 4.1, 4.5))), 'white', 1)
        m.add(box(2.6, 1.2, 0.3, 0.1, at=o + V((-2.4, s * 3.1, 4.9))), 'vent', 1)
        m.add(box(0.2, 0.7, 0.36, 0.1, at=o + V((-4.12, s * 3.2, 4.45))), 'red', 1)
    lights(o, 1, 4.33, 1.95, 1.3)
    hazard(m, 'x', o.y - 2.1, o.y + 2.1, 1.25, 1.65, 4.33, 4, t=0.08, part=1)
    for s in (1, -1):
        m.add(box(1.3, 1.5, 0.1, 0.03, 1, at=o + V((2.6, s * 3.15, 4.06)), rot=(0, 30, 0)), 'white', 1)
    m.add(box(0.4, 3.8, 1.2, 0.15, at=o + V((-3.85, 0, 3.4))), 'team_dk', 1)
    m.add(cyl(0.05, 2.6, 5, at=o + V((-3.7, 1.9, 4.9))), 'steel', 1)
    mount(o, 1)
    # tracks: a core inside the stock tread band, road wheels on the outside
    cx, cz = 0.0, -0.3
    core = [(cx + (x - cx) * 0.93, cz + (z - cz) * 0.9) for x, z in TRACK]
    for part, P, s in ((4, PTR, -1), (5, PTL, 1)):
        b = prism(core, 2.7, 'y', at=P + V((0, s * 0.6, 0)))
        paint(b, 'dark'); m.add(b, part=part)
        for wx, wz, r in ((-3.0, -1.0, 0.85), (-1.0, -1.1, 0.8), (1.0, -1.1, 0.8), (3.0, -0.95, 0.85), (-2.0, 1.0, 0.8)):
            b = lathe([(r, -0.12), (r, 0.0), (r * 0.8, 0.14), (r * 0.45, 0.14), (r * 0.4, 0.22), (0, 0.22)], 12, axis='y')
            if s < 0:
                xf(b, scale=(1, -1, 1))
            xf(b, P + V((wx, s * 1.95, wz)))
            paint(b, 'steel'); paint(b, 'team', lambda c, n: math.hypot(c.x - P.x - wx, c.z - P.z - wz) < r * 0.5); m.add(b, part=part)

    # ---- winged body
    o = OF
    m.add(box(8.0, 3.7, 1.7, 0.8, 4, at=o + V((0, 0, 2.15))), 'team', 2)
    b = lathe([(1.25, 3.4), (1.1, 4.2), (0.45, 4.75), (0, 4.8)], 12, axis='x')
    xf(b, scale=(1, 1.3, 0.62)); xf(b, o + V((0, 0, 2.15))); paint(b, 'white'); m.add(b, part=2)
    wing = [(3.4, 1.5), (0.6, 5.0), (-2.4, 5.0), (-4.0, 3.4), (-4.0, 1.5)]
    for s in (1, -1):
        b = prism([(x, s * y) for x, y in wing], 0.36, 'z', r=0.14, at=o + V((0, 0, 2.85)))
        paint(b, 'team'); paint(b, 'white', lambda c, n: abs(c.y - o.y) > 4.25); m.add(b, part=2)
        b = prism([(-0.2, 2.9), (-2.4, 2.9), (-3.0, 4.3), (-2.2, 4.3)], 0.3, 'y', r=0.1, at=o + V((0, s * 4.8, 0)))
        paint(b, 'team_dk'); m.add(b, part=2)
        m.add(box(2.2, 0.9, 0.7, 0.25, at=o + V((0.6, s * 2.0, 2.5))), 'vent', 2)
        m.add(box(0.2, 0.7, 0.36, 0.1, at=o + V((-4.0, s * 2.6, 2.85))), 'red', 2)
    b = lathe([(1.15, 1.35), (1.5, 1.2), (1.5, 1.05), (1.2, 1.02), (1.1, 1.5), (0, 1.5)], 14, at=o)
    paint(b, 'dark'); paint(b, 'glow_o', lambda c, n: math.hypot(c.x - o.x, c.y - o.y) < 1.15 and c.z > 1.3); m.add(b, part=2)
    lights(o, 2, 3.95, 2.2, 1.0)
    for s in (1, -1):
        m.add(box(0.55, 2.3, 0.08, 0.02, 1, at=o + V((-0.9, s * 3.3, 3.04))), 'white', 2)
        m.add(box(0.3, 2.3, 0.08, 0.02, 1, at=o + V((-1.7, s * 3.3, 3.04))), 'yellow', 2)
    m.add(box(3.0, 1.2, 0.1, 0.03, 1, at=o + V((2.1, 0, 3.0))), 'team_dk', 2)
    m.add(box(0.4, 3.0, 1.0, 0.15, at=o + V((-4.0, 0, 3.3))), 'team_dk', 2)
    mount(o, 2)
    # foot: from the pivot outwards and down to the ground (local z = -3)
    m.add(pipe([PF + V((0, 0, 0)), PF + V((1.6, 0, -0.9)), PF + V((2.9, 0, -2.6))], 0.24, 8, bend=0.5), 'steel', 6)
    m.add(box(1.7, 0.8, 0.6, 0.2, at=PF + V((0.8, 0, -0.35)), rot=(0, 30, 0)), 'team', 6)
    m.add(lathe([(0.8, -3.0), (0.8, -2.8), (0.5, -2.55), (0, -2.55)], 10, at=PF + V((2.95, 0, 0))), 'dark', 6)

    # ---- wheel: local axle along y, outer face at y = -1, inner (pivot) at 0
    b = lathe([(0, -0.93), (0.28, -0.93), (0.34, -0.84), (0.56, -0.8), (0.63, -0.98), (0.84, -1.0), (1.0, -0.8),
               (1.0, -0.2), (0.84, 0.0), (0, 0.0)], 14, axis='y', at=PW)
    rr = lambda c: math.hypot(c.x - PW.x, c.z - PW.z)
    paint(b, 'rubber'); paint(b, 'steel', lambda c, n: rr(c) < 0.62); paint(b, 'team', lambda c, n: rr(c) < 0.3 and c.y < PW.y - 0.5)
    m.add(b, part=3)
    for k in range(5):
        a = math.radians(72 * k)
        m.add(box(0.16, 0.1, 0.16, 0.0, at=PW + V((0.44 * math.cos(a), -0.83, 0.44 * math.sin(a)))), 'dark', 3)

    # ---- cannon: pivot at the trunnion, barrel towards +x
    m.add(box(2.9, 2.5, 1.7, 0.5, 3, at=PC + V((-0.65, 0, 1.05))), 'team', 7)
    m.add(box(1.4, 2.7, 0.9, 0.3, at=PC + V((0, 0, 0.3))), 'lgrey', 7)
    m.add(cyl(0.38, 3.2, 10, axis='y', at=PC), 'steel', 7)
    m.add(lathe([(1.0, 0.6), (1.0, 1.0), (0.72, 1.4), (0.45, 1.4)], 12, axis='x', at=PC + V((0, 0, 1.05))), 'lgrey', 7)
    b = lathe([(0.42, 1.2), (0.42, 2.95), (0.6, 3.0), (0.6, 3.72), (0.52, 3.8), (0.36, 3.8), (0.36, 3.0), (0, 3.0)], 12, axis='x', at=PC + V((0, 0, 1.05)))
    paint(b, 'steel'); paint(b, 'dark', lambda c, n: c.x - PC.x > 2.97)
    paint(b, 'black', lambda c, n: math.hypot(c.y - PC.y, c.z - PC.z - 1.05) < 0.37 and c.x - PC.x > 2.9); m.add(b, part=7)
    for x in (1.7, 2.1, 2.5):
        m.add(lathe([(0.42, x - 0.1), (0.54, x - 0.05), (0.54, x + 0.05), (0.42, x + 0.1)], 12, axis='x', at=PC + V((0, 0, 1.05))), 'dark', 7)
    m.add(box(1.3, 0.6, 0.4, 0.12, at=PC + V((-0.7, 0.7, 2.0))), 'dark', 7)
    m.add(box(0.2, 0.4, 0.26, 0.06, at=PC + V((-0.02, 0.7, 2.0))), 'glow_o', 7)
    m.add(box(1.6, 1.4, 0.2, 0.08, at=PC + V((-1.0, -0.4, 1.95))), 'vent', 7)
    m.add(box(0.3, 1.8, 0.9, 0.12, at=PC + V((-2.05, 0, 1.05))), 'team_dk', 7)

    # ---- grabber arm
    P = PA[0]
    m.add(box(5.0, 1.2, 0.75, 0.3, at=P + V((2.5, 0, 0))), 'white', 8)
    m.add(box(2.2, 1.3, 0.34, 0.1, at=P + V((2.5, 0, 0))), 'team', 8)
    for x in (0.0, 5.0):
        m.add(cyl(0.5, 1.9, 10, axis='y', at=P + V((x, 0, 0))), 'dark', 8)
    m.add(pipe([P + V((0.7, 0, 0.47)), P + V((4.3, 0, 0.47))], 0.13, 6), 'steel', 8)
    P = PA[1]
    m.add(box(3.5, 1.0, 0.65, 0.25, at=P + V((1.75, 0, 0))), 'white', 9)
    m.add(box(0.6, 1.1, 0.75, 0.1, at=P + V((1.75, 0, 0))), 'yellow', 9)
    m.add(cyl(0.42, 1.7, 10, axis='y', at=P + V((3.5, 0, 0))), 'dark', 9)
    P = PA[2]
    m.add(box(1.5, 1.3, 1.3, 0.35, 3, at=P + V((0.95, 0, 0))), 'team', 10)
    m.add(cyl(0.5, 0.5, 12, axis='x', at=P + V((0.28, 0, 0))), 'steel', 10)
    m.add(cyl(0.3, 1.5, 10, axis='z', at=P + V((1.5, 0, 0))), 'dark', 10)
    claw = [(0.2, -0.2), (0.9, -0.6), (2.2, -0.9), (2.2, -1.3), (0.8, -1.7), (0.2, -1.0)]
    for part, s in ((11, 1), (12, -1)):
        P = PA[part - 8]
        b = prism([(x, s * z) for x, z in (claw if s > 0 else claw[::-1])], 0.9, 'y', r=0.12, at=P)
        paint(b, 'steel'); paint(b, 'yellow', lambda c, n: c.x - P.x > 1.75); m.add(b, part=part)
    return m.finish(out, bake)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    build(args[0], bake='nobake' not in args)
