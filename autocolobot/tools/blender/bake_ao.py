#!/usr/bin/env python3
"""Bake ambient occlusion for the duel's models into the engine's second texture (no Blender needed).

The engine multiplies a model triangle's colour by its second texture (ENG_RSTATE_DUAL_BLACK =
MODULATE, engine.cpp SetState) sampled with the triangle's second UV set. In the old .mod format a
triangle's `texNum2` picks that texture: 1 = the level's "dirty" texture (none in the code battle),
n = textures/dirtyNN.png. So an AO atlas is data only: this script gives every triangle its own
chart in an atlas (uv2), ray-casts AO per texel (numpy) against the part itself, its neighbours in
the assembled object and the ground, writes textures/dirtyNN.png and the .mod files with
texNum2 = NN. Geometry, uv1, textures and team colour are untouched.

  bake_ao.py <stock data dir> <out overlay dir> [group ...]      groups: robots buildings

Triangles with a PART1..3 state (tracks, lights the engine animates) and medium/low LOD triangles
(the loader drops them) are left as they are.
"""
import math
import os
import sys
from multiprocessing import Pool

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import colobot_mod as cmod  # noqa: E402

PI = math.pi
# target: (file, [(occluder file, (x, y, z), rotY)], ground y or None)   -- part frames, Colobot axes
W = [('lem2w.mod', (-3, 1, -3), 0), ('lem2w.mod', (-3, 1, 3), PI), ('lem2w.mod', (2, 1, -3), 0), ('lem2w.mod', (2, 1, 3), PI)]
GROUPS = {
    'robots': dict(num=60, size=1024, texel=0.11, dmax=3.0, parts=[
        ('lem1w.mod', W, 0.0),
        ('lem1wt.mod', W, 0.0),
        ('lem2w.mod', [], None),
        ('lem1t.mod', [('lem2t.mod', (0, 2, -3), 0), ('lem3t.mod', (0, 2, 3), 0)], 0.0),
        ('lem2t.mod', [('lem1t.mod', (0, -2, 3), 0)], -2.0),
        ('lem3t.mod', [('lem1t.mod', (0, -2, -3), 0)], -2.0),
        ('lem1f.mod', [('lem2f.mod', (1.7, 3, 0), 0), ('lem2f.mod', (-1.8, 3, -1.5), 2 * PI / 3),
                       ('lem2f.mod', (-1.8, 3, 1.5), -2 * PI / 3)], None),
        ('lem2f.mod', [], None),
        ('canon.mod', [], None),
        ('lem2.mod', [], None), ('lem3.mod', [], None), ('lem4.mod', [], None),
        ('lem5.mod', [], None), ('lem6.mod', [], None), ('lem4s.mod', [], None),
    ]),
    'buildings': dict(num=61, size=1024, texel=0.30, dmax=7.0, parts=[
        ('convert1.mod', [], 0.0), ('convert2.mod', [], None), ('convert3.mod', [], None),
        ('factory1.mod', [], 0.0), ('factory2.mod', [], None),
        ('energy.mod', [], 0.0), ('station.mod', [], 0.0),
        ('search1.mod', [], 0.0), ('search2.mod', [], None), ('search3.mod', [], None),
        ('derrick1.mod', [], 0.0), ('derrick2.mod', [], None),
    ]),
}
PART_STATES = cmod.STATE_PART1 | cmod.STATE_PART2 | cmod.STATE_PART3
RAYS = 48
GAMMA = 1.7         # output = (1 - occlusion) ^ GAMMA: deepens the half-occluded areas (reads at gameplay distance)
FLOOR = 0.22        # darkest value


def tri_array(model, offset=(0, 0, 0), roty=0.0):
    a = np.array([[v.co for v in t.v] for t in model.engine_triangles()], dtype=np.float64).reshape(-1, 3, 3)
    if roty:
        c, s = math.cos(roty), math.sin(roty)
        x, z = a[..., 0].copy(), a[..., 2].copy()
        a[..., 0] = x * c + z * s
        a[..., 2] = -x * s + z * c
    return a + np.array(offset, dtype=np.float64)


def hemisphere(n):
    """n cosine-weighted directions around +z (Fibonacci spiral)."""
    i = np.arange(n) + 0.5
    r = np.sqrt(i / n)
    phi = i * PI * (3.0 - math.sqrt(5.0))
    return np.stack([r * np.cos(phi), r * np.sin(phi), np.sqrt(1.0 - r * r)], axis=1)


HEMI = hemisphere(RAYS)


def bake_cell(job):
    """AO for the s x s texels of one triangle's chart."""
    p, nrm, s, g, scene, dmax = job
    n = nrm / (np.linalg.norm(nrm) + 1e-20)
    # texel -> clamped barycentrics
    c = (np.arange(s) + 0.5 - g) / (s - 2.0 * g)
    b1, b2 = np.meshgrid(c, c)          # b1 along x (u), b2 along y (v)
    b1 = np.clip(b1, 0.0, 1.0)
    b2 = np.clip(b2, 0.0, 1.0)
    over = np.maximum(b1 + b2, 1.0)
    b1, b2 = b1 / over, b2 / over
    pts = (p[0] * (1 - b1 - b2)[..., None] + p[1] * b1[..., None] + p[2] * b2[..., None]).reshape(-1, 3)
    pts = pts + n * 0.03
    # cull the scene to triangles near this one
    centre = p.mean(axis=0)
    rad = np.linalg.norm(p - centre, axis=1).max()
    sc = scene.mean(axis=1)
    srad = np.linalg.norm(scene - sc[:, None, :], axis=2).max(axis=1)
    near = np.linalg.norm(sc - centre, axis=1) < rad + srad + dmax
    tri = scene[near]
    if len(tri) == 0:
        return np.ones((s, s))
    # directions around n
    t1 = np.cross(n, (1.0, 0.0, 0.0) if abs(n[0]) < 0.9 else (0.0, 1.0, 0.0))
    t1 /= np.linalg.norm(t1)
    t2 = np.cross(n, t1)
    d = HEMI[:, 0:1] * t1 + HEMI[:, 1:2] * t2 + HEMI[:, 2:3] * n          # (R, 3)
    v0, e1, e2 = tri[:, 0], tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]
    pvec = np.cross(d[:, None, :], e2[None, :, :])                        # (R, M, 3)
    det = np.einsum('mk,rmk->rm', e1, pvec)
    ok = np.abs(det) > 1e-9
    inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)                 # (R, M)
    tvec = pts[:, None, :] - v0[None, :, :]                               # (P, M, 3)
    u = np.einsum('pmk,rmk->prm', tvec, pvec) * inv
    qvec = np.cross(tvec, e1[None, :, :])                                 # (P, M, 3)
    v = np.einsum('rk,pmk->prm', d, qvec) * inv
    t = np.einsum('mk,pmk->pm', e2, qvec)[:, None, :] * inv
    hit = ok[None] & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0.02) & (t < dmax)
    occ = np.where(hit, 1.0 - t / dmax, 0.0).max(axis=2).mean(axis=1)     # (P,)
    return (1.0 - occ).reshape(s, s)


def bake_group(name, data, out, jobs=4):
    cfg = GROUPS[name]
    N = cfg['size']
    models, cells, work = {}, [], []
    cache = {}

    def load(f):
        if f not in cache:
            cache[f] = cmod.read(os.path.join(data, 'models', f))
        return cache[f]

    for f, occluders, ground in cfg['parts']:
        m = load(f)
        models[f] = m
        own = tri_array(m)
        scene = [own] + [tri_array(load(of), off, rot) for of, off, rot in occluders]
        if ground is not None:
            L = 200.0
            scene.append(np.array([[[-L, ground, -L], [L, ground, -L], [L, ground, L]],
                                   [[-L, ground, -L], [L, ground, L], [-L, ground, L]]]))
        scene = np.concatenate(scene)
        for t in m.triangles:
            if not t.engine_visible or (t.state & PART_STATES):
                continue
            p = np.array([v.co for v in t.v], dtype=np.float64)
            nrm = np.cross(p[1] - p[0], p[2] - p[0])
            area = 0.5 * np.linalg.norm(nrm)
            if area < 1e-8:
                continue
            vn = np.array([v.no for v in t.v]).sum(axis=0)
            if np.dot(nrm, vn) < 0:
                nrm = -nrm
            # chart: a right triangle in an s x s cell; s from the longest edge
            edge = max(np.linalg.norm(p[1] - p[0]), np.linalg.norm(p[2] - p[0]), np.linalg.norm(p[2] - p[1]))
            s = 8
            while s < 64 and (s - 3) * cfg['texel'] < edge:
                s *= 2
            cells.append([f, t, s, 0, 0])
            work.append((p, nrm, s, 1.5, scene, cfg['dmax']))
    # shelf-pack the power-of-two cells, biggest first; shrink the biggest cells if they do not fit
    while True:
        order = sorted(range(len(cells)), key=lambda i: -cells[i][2])
        x = y = 0
        rowh = 0
        fits = True
        for i in order:
            s = cells[i][2]
            if x + s > N:
                x, y, rowh = 0, y + rowh, 0
            if y + s > N:
                fits = False
                break
            cells[i][3], cells[i][4] = x, y
            x += s
            rowh = max(rowh, s)
        if fits:
            break
        big = max(c[2] for c in cells)
        if big <= 8:
            raise SystemExit('%s: atlas %d too small' % (name, N))
        for i, c in enumerate(cells):
            if c[2] == big:
                c[2] = big // 2
                work[i] = work[i][:2] + (big // 2,) + work[i][3:]
    texels = sum(c[2] * c[2] for c in cells)
    print('%s: %d triangles in %d parts, %d texels of %d (%.0f%%)' %
          (name, len(cells), len(models), texels, N * N, 100.0 * texels / (N * N)), flush=True)
    with Pool(jobs) as pool:
        res = pool.map(bake_cell, work, chunksize=16)
    atlas = np.ones((N, N))
    for (f, t, s, x, y), ao in zip(cells, res):
        atlas[y:y + s, x:x + s] = ao
        g = 1.5
        corners = ((x + g, y + g), (x + s - g, y + g), (x + g, y + s - g))
        for v, (cx, cy) in zip(t.v, corners):
            v.uv2 = (np.float32(cx / N).item(), np.float32(cy / N).item())
        t.tex_num2 = cfg['num']
    img = np.clip(np.clip(atlas, 0.0, 1.0) ** GAMMA, FLOOR, 1.0)
    os.makedirs(os.path.join(out, 'textures'), exist_ok=True)
    os.makedirs(os.path.join(out, 'models'), exist_ok=True)
    tex = os.path.join(out, 'textures', 'dirty%02d.png' % cfg['num'])
    Image.fromarray((img * 255.0 + 0.5).astype(np.uint8), 'L').save(tex, optimize=True)
    for f, m in models.items():
        cmod.write(m, os.path.join(out, 'models', f))
    print('%s: %s (%d bytes), mean %.3f' % (name, tex, os.path.getsize(tex), img.mean()), flush=True)


if __name__ == '__main__':
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    for grp in (sys.argv[3:] or list(GROUPS)):
        bake_group(grp, sys.argv[1], sys.argv[2])
