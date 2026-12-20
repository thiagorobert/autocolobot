#!/usr/bin/env python3
"""A rounder wheel for the wheeled robots (lem2w.mod), generated from a lathe profile.

  make_wheel.py <stock lem2w.mod> <out lem2w.mod> [segments=24]

Stock: a 15-sided cylinder, radius 1, z from -1 (outer face) to 0 (inner face), origin on the axle at
the inner face (the pivot the engine spins it around: unchanged). New: 24 sides, a recessed rim, a tyre
with rounded shoulders and smooth normals. Same texture regions of lemt.png (the wheel picture for both
faces, the tread strip around), same materials (copied from the stock triangles).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import colobot_mod as cmod  # noqa: E402

# (radius, z, kind) from the outer face's centre round to the inner face's centre
PROFILE = [(0.00, -0.90), (0.54, -0.90), (0.62, -1.00), (0.86, -1.00), (0.965, -0.91), (1.00, -0.78),
           (1.00, -0.20), (0.90, 0.00), (0.00, 0.00)]
SMOOTH = {3, 4, 5, 6, 7}            # profile vertices with averaged normals (the tyre's shoulders)
TREAD = {4, 5}                      # profile segments i -> i+1 textured with the tread strip
FACE_C, FACE_R = (575.0 / 1024, 704.0 / 1024), 63.0 / 1024
TREAD_U = (930.0 / 1024, 1018.0 / 1024)
TREAD_V = (194.0 / 1024, 222.0 / 1024)


def build(stock, seg=24):
    side = next(t for t in stock.engine_triangles() if abs(t.v[0].no[2]) > 0.9)
    tread = next(t for t in stock.engine_triangles() if abs(t.v[0].no[2]) < 0.1)
    n = len(PROFILE)
    # normal of each profile segment in the (r, z) plane: (dz, -dr) rotated to point outwards
    segn = []
    for i in range(n - 1):
        dr, dz = PROFILE[i + 1][0] - PROFILE[i][0], PROFILE[i + 1][1] - PROFILE[i][1]
        ln = math.hypot(dr, dz)
        segn.append((dz / ln, -dr / ln))        # (nr, nz); the profile runs outer face -> tread -> inner face
    def vnormal(i, s):
        """Normal (nr, nz) of profile vertex i as seen from segment s."""
        if i in SMOOTH and 0 < i < n - 1:
            a, b = segn[i - 1], segn[i]
            x, y = a[0] + b[0], a[1] + b[1]
            ln = math.hypot(x, y)
            return (x / ln, y / ln)
        return segn[s]
    def vert(i, s, k):
        r, z = PROFILE[i]
        a = 2.0 * math.pi * k / seg
        c, sn = math.cos(a), math.sin(a)
        nr, nz = vnormal(i, s)
        if s in TREAD:
            u = TREAD_U[0] + (TREAD_U[1] - TREAD_U[0]) * (z + 1.0)
            v = TREAD_V[0] + (TREAD_V[1] - TREAD_V[0]) * (0.5 * (k % 2) if k % 2 else 0.0)
            uv = (u, v)
        else:
            uv = (FACE_C[0] + FACE_R * r * c, FACE_C[1] - FACE_R * r * sn)
        return cmod.Vertex((r * c, r * sn, z), (nr * c, nr * sn, nz), uv)
    out = cmod.Model()
    out.reserved = stock.reserved
    def emit(proto, a, b, c):
        ax = [b.co[i] - a.co[i] for i in range(3)]
        bx = [c.co[i] - a.co[i] for i in range(3)]
        cr = (ax[1] * bx[2] - ax[2] * bx[1], ax[2] * bx[0] - ax[0] * bx[2], ax[0] * bx[1] - ax[1] * bx[0])
        if cr[0] ** 2 + cr[1] ** 2 + cr[2] ** 2 < 1e-12:
            return
        nn = [a.no[i] + b.no[i] + c.no[i] for i in range(3)]
        t = proto.copy()
        t.v = [a, b, c] if sum(cr[i] * nn[i] for i in range(3)) > 0 else [a, c, b]
        out.triangles.append(t)
    for s in range(n - 1):
        proto = tread if s in TREAD else side
        for k in range(seg):
            a, b = vert(s, s, k), vert(s + 1, s, k)
            c, d = vert(s + 1, s, k + 1), vert(s, s, k + 1)
            if s in TREAD:      # the tread tile repeats every two segments
                v0 = TREAD_V[0] + (TREAD_V[1] - TREAD_V[0]) * 0.5 * (k % 2)
                v1 = v0 + (TREAD_V[1] - TREAD_V[0]) * 0.5
                a.uv1, b.uv1 = (a.uv1[0], v0), (b.uv1[0], v0)
                c.uv1, d.uv1 = (c.uv1[0], v1), (d.uv1[0], v1)
            emit(proto, a, b, c)
            emit(proto, a, c, d)
    return out


if __name__ == '__main__':
    m = build(cmod.read(sys.argv[1]), int(sys.argv[3]) if len(sys.argv) > 3 else 24)
    cmod.write(m, sys.argv[2])
    print('%s: %d triangles' % (sys.argv[2], len(m.triangles)))
