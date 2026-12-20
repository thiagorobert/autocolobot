#!/usr/bin/env python3
"""Colobot "old" binary model format (.mod, revision 1 version 2) reader/writer.

This is the only model format the engine loads (COldModelManager::LoadModel always
reads ModelFormat::Old, src/graphics/engine/oldmodelmanager.cpp). No dependencies:
usable from plain Python and from Blender (io_colobot_mod.py imports it).

Layout (little-endian), see src/graphics/model/model_input.cpp ReadOldModelV3:
  header, 52 bytes: revision, version, totalTriangles, reserved[10]   (13 x int32)
  per triangle, 232 bytes:
    used, selected (2 x int8), 2 bytes padding
    3 vertices x (coord xyz, normal xyz, uv1, uv2) = 3 x 10 float32
    material: diffuse rgba, ambient rgba, specular rgba, emissive rgba, power (17 float32)
    texName: char[20] (NUL-terminated, the rest is whatever the old editor left there)
    min, max (float32): LOD range. The engine keeps only 0..100 ("high") and
                        0..1000000 ("constant") and drops 100..200 and 200..1000000.
    state (int32): old render state bits (STATE_*)
    texNum2 (int16): 0 none, 1 = the level's "dirty" texture, n = dirtyNN.png
    reserved2..4 (3 x int16)

Every byte is kept (padding, the bytes after the texture name's NUL, reserved words),
so read() followed by write() reproduces the file exactly.

CLI:
  colobot_mod.py info FILE...        triangles per LOD, textures, states, bounding box
  colobot_mod.py roundtrip FILE...   read + write, compare bytes
"""
import struct
import sys

HEADER = struct.Struct('<13i')
TRI = struct.Struct('<bb2s30f17f20sffi4h')
assert HEADER.size == 52 and TRI.size == 232

# old render state bits the loader understands (model_io_structs.h ModelRenderState)
STATE_TTEXTURE_BLACK = 1      # black of the texture is transparent
STATE_TTEXTURE_WHITE = 2      # white of the texture is transparent
STATE_PART1 = 256             # engine "special marks": triangles the engine re-textures/hides
STATE_PART2 = 512             # (tracks' moving UVs, etc.)
STATE_PART3 = 1024
STATE_2FACE = 4096            # double sided
STATE_ALPHA = 8192            # alpha channel transparency

LOD_HIGH = (0.0, 100.0)
LOD_MEDIUM = (100.0, 200.0)
LOD_LOW = (200.0, 1000000.0)
LOD_CONSTANT = (0.0, 1000000.0)


class Vertex:
    __slots__ = ('co', 'no', 'uv1', 'uv2')

    def __init__(self, co, no, uv1, uv2=(0.0, 0.0)):
        self.co = tuple(co)
        self.no = tuple(no)
        self.uv1 = tuple(uv1)
        self.uv2 = tuple(uv2)

    def copy(self):
        return Vertex(self.co, self.no, self.uv1, self.uv2)


class Triangle:
    __slots__ = ('used', 'selected', 'pad', 'v', 'diffuse', 'ambient', 'specular', 'emissive',
                 'power', 'tex_raw', 'min', 'max', 'state', 'tex_num2', 'reserved')

    def __init__(self):
        self.used = 1
        self.selected = 0
        self.pad = b'\0\0'
        self.v = [None, None, None]
        self.diffuse = (1.0, 1.0, 1.0, 0.0)
        self.ambient = (0.5, 0.5, 0.5, 0.0)
        self.specular = (0.0, 0.0, 0.0, 0.0)
        self.emissive = (0.0, 0.0, 0.0, 0.0)
        self.power = 0.0
        self.tex_raw = b'\0' * 20
        self.min, self.max = LOD_CONSTANT
        self.state = 0
        self.tex_num2 = 0
        self.reserved = (0, 0, 0)

    @property
    def tex(self):
        """Texture name as stored (the engine swaps bmp/tga for png when loading)."""
        return self.tex_raw.split(b'\0', 1)[0].decode('latin-1')

    @tex.setter
    def tex(self, name):
        b = name.encode('latin-1')
        if len(b) > 19:
            raise ValueError('texture name longer than 19 bytes: %r' % name)
        if b != self.tex_raw.split(b'\0', 1)[0]:
            self.tex_raw = b + b'\0' * (20 - len(b))

    @property
    def lod(self):
        return (self.min, self.max)

    @property
    def engine_visible(self):
        """True when the engine's loader keeps this triangle (drops medium and low LOD)."""
        return self.lod not in (LOD_MEDIUM, LOD_LOW)

    def material_key(self):
        return (self.diffuse, self.ambient, self.specular, self.emissive, self.power,
                self.tex_raw, self.state, self.tex_num2, self.used, self.selected,
                self.pad, self.reserved)

    def copy(self):
        t = Triangle()
        for s in self.__slots__:
            setattr(t, s, getattr(self, s))
        t.v = [v.copy() if v is not None else None for v in self.v]
        return t


class Model:
    def __init__(self):
        self.revision = 1
        self.version = 2
        self.reserved = (0,) * 10
        self.triangles = []

    def engine_triangles(self):
        return [t for t in self.triangles if t.engine_visible]


def read(path_or_bytes):
    data = path_or_bytes if isinstance(path_or_bytes, (bytes, bytearray)) else open(path_or_bytes, 'rb').read()
    h = HEADER.unpack_from(data, 0)
    m = Model()
    m.revision, m.version, n = h[0], h[1], h[2]
    m.reserved = tuple(h[3:])
    if (m.revision, m.version) != (1, 2):
        raise ValueError('only the old format revision 1 version 2 is supported, got %d.%d' % (m.revision, m.version))
    if len(data) != HEADER.size + n * TRI.size:
        raise ValueError('size mismatch: %d bytes for %d triangles' % (len(data), n))
    for i in range(n):
        f = TRI.unpack_from(data, HEADER.size + i * TRI.size)
        t = Triangle()
        t.used, t.selected, t.pad = f[0], f[1], f[2]
        for k in range(3):
            o = 3 + k * 10
            t.v[k] = Vertex(f[o:o + 3], f[o + 3:o + 6], f[o + 6:o + 8], f[o + 8:o + 10])
        o = 33
        t.diffuse, t.ambient, t.specular, t.emissive = f[o:o + 4], f[o + 4:o + 8], f[o + 8:o + 12], f[o + 12:o + 16]
        t.power = f[o + 16]
        t.tex_raw = f[50]
        t.min, t.max, t.state, t.tex_num2 = f[51], f[52], f[53], f[54]
        t.reserved = tuple(f[55:58])
        m.triangles.append(t)
    return m


def _pack_float_exact(values):
    # struct rejects floats outside float32 range and rounds doubles; values coming
    # from read() are already float32-representable, so packing is exact.
    return values


def dumps(m):
    out = [HEADER.pack(m.revision, m.version, len(m.triangles), *m.reserved)]
    for t in m.triangles:
        f = [t.used, t.selected, t.pad]
        for v in t.v:
            f.extend(v.co)
            f.extend(v.no)
            f.extend(v.uv1)
            f.extend(v.uv2)
        f.extend(t.diffuse)
        f.extend(t.ambient)
        f.extend(t.specular)
        f.extend(t.emissive)
        f.append(t.power)
        f.append(t.tex_raw)
        f.extend((t.min, t.max, t.state, t.tex_num2))
        f.extend(t.reserved)
        out.append(TRI.pack(*f))
    return b''.join(out)


def write(m, path):
    with open(path, 'wb') as fh:
        fh.write(dumps(m))


def info(m):
    import collections
    lods = collections.Counter(t.lod for t in m.triangles)
    vis = m.engine_triangles()
    tex = collections.Counter((t.tex, t.tex_num2, t.state) for t in vis)
    cos = [v.co for t in vis for v in t.v]
    bb = None
    if cos:
        bb = tuple((min(c[i] for c in cos), max(c[i] for c in cos)) for i in range(3))
    return {'total': len(m.triangles), 'engine': len(vis), 'lods': dict(lods), 'tex': dict(tex), 'bbox': bb}


def main(argv):
    if len(argv) < 3 or argv[1] not in ('info', 'roundtrip'):
        print(__doc__)
        return 2
    bad = 0
    for p in argv[2:]:
        data = open(p, 'rb').read()
        m = read(data)
        if argv[1] == 'roundtrip':
            ok = dumps(m) == data
            bad += not ok
            print('%s %s (%d triangles)' % ('OK  ' if ok else 'DIFF', p, len(m.triangles)))
        else:
            i = info(m)
            print('%s: %d triangles in the file, %d the engine keeps' % (p, i['total'], i['engine']))
            print('  lods: ' + ', '.join('%g..%g: %d' % (k[0], k[1], n) for k, n in sorted(i['lods'].items())))
            for (tex, n2, state), n in sorted(i['tex'].items()):
                print('  %5d  tex=%-14s tex2=%d state=%d' % (n, tex, n2, state))
            if i['bbox']:
                print('  bbox x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f' % sum(i['bbox'], ()))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
