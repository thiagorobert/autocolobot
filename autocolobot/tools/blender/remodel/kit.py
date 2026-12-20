"""Remodel kit: scripted hard-surface modelling for the engine's .mod parts (run inside `blender -b`).

One object = one script (factory.py, ...) that builds an assembled mesh out of rounded pieces, tags every
face with a kit material and a part number, and calls Model.finish():
  - smooth normals (sharp above 40 degrees) + weighted normals,
  - uv1 -> a flat swatch of the shared team-coloured palette texture `ackit.png`,
  - uv2 -> a unique unwrap; Cycles bakes AO x edge wear x panel lines x grime into `dirtyNN.png`
    (the engine multiplies the second texture in),
  - one .mod per part (coordinates relative to the part's pivot/rest pose).
Blender axes here: +X front, +Z up, +Y = the engine's +Z (the export swaps y/z and the winding).
"""
import bpy, bmesh, math, os, struct, sys, zlib
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import colobot_mod as cm

KIT_TEX = 'ackit.png'
# KIT_DETAIL=low: about half the triangles (one bevel segment, fewer lathe / pipe / fillet steps) for weak devices
LOW = os.environ.get('KIT_DETAIL', '') == 'low'


def _n(n, least=6):
    return max(least, int(round(n * 0.6))) if LOW else n

# name: (rgb, bake pattern).  Team colour = the engine's reference blue (hue-shifted per team); every
# other swatch stays out of the hue band 166..238 degrees (neutral or warm) so it is never recoloured.
PALETTE = [
    ('team',    (10, 166, 254), 'panel'),
    ('team_dk', (6, 112, 172),  'panel'),
    ('white',   (236, 233, 226), 'panel'),
    ('lgrey',   (176, 173, 166), 'panel'),
    ('mgrey',   (112, 110, 105), 'plain'),
    ('dark',    (62, 60, 57),   'plain'),
    ('black',   (30, 29, 27),   'plain'),
    ('yellow',  (250, 190, 22), 'plain'),
    ('orange',  (255, 122, 12), 'plain'),
    ('red',     (240, 52, 36),  'plain'),
    ('glow',    (255, 244, 205), 'glow'),
    ('glow_g',  (110, 255, 120), 'glow'),
    ('glow_o',  (255, 170, 40), 'glow'),
    ('copper',  (196, 116, 62), 'plain'),
    ('vent',    (52, 50, 48),   'louver'),
    ('vent_l',  (150, 148, 142), 'louver'),
    ('glass',   (24, 22, 20),   'glow'),
    ('rubber',  (40, 39, 38),   'plain'),
    ('steel',   (205, 203, 198), 'plain'),
    ('floor',   (92, 90, 86),   'plate'),
]
MATS = [p[0] for p in PALETTE]
MI = {n: i for i, n in enumerate(MATS)}
GRID = 8  # swatch cells per row of the palette texture


def swatch_uv(i):
    return ((i % GRID + 0.5) / GRID, (i // GRID + 0.5) / GRID)   # v measured from the top (engine convention)


def write_png(path, w, h, rows, channels):
    """rows: bytes, top row first; channels 1 (grey) or 3 (rgb)."""
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    stride = w * channels
    raw = b''.join(b'\0' + rows[y * stride:(y + 1) * stride] for y in range(h))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, {1: 0, 3: 2}[channels], 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def write_palette(path, size=256):
    cell = size // GRID
    px = bytearray(size * size * 3)
    for y in range(size):
        for x in range(size):
            i = (y // cell) * GRID + x // cell
            c = PALETTE[i][1] if i < len(PALETTE) else (128, 128, 128)
            px[(y * size + x) * 3:(y * size + x) * 3 + 3] = bytes(c)
    write_png(path, size, size, bytes(px), 3)


# ---------------------------------------------------------------- pieces (each returns a bmesh)
def _v(p):
    return Vector(p)


def bevel(bm, r, seg=2, angle=30.0):
    """Round every edge sharper than `angle` degrees."""
    if r <= 0:
        return bm
    if LOW:
        seg = 1
    a = math.radians(angle)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > a]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=r, offset_type='OFFSET', segments=seg, profile=0.5,
                        affect='EDGES', clamp_overlap=True)
    return bm


def xf(bm, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    m = Matrix.Translation(loc) @ (Matrix.Rotation(math.radians(rot[2]), 4, 'Z') @ Matrix.Rotation(math.radians(rot[1]), 4, 'Y')
                                   @ Matrix.Rotation(math.radians(rot[0]), 4, 'X')) @ Matrix.Diagonal((*scale, 1))
    bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    if scale[0] * scale[1] * scale[2] < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    return bm


def box(sx, sy, sz, r=0.0, seg=2, at=(0, 0, 0), rot=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    bevel(bm, min(r, 0.49 * min(sx, sy, sz)), seg)
    return xf(bm, at, rot)


def cyl(r, h, n=20, r2=None, bev=0.0, seg=2, axis='z', at=(0, 0, 0)):
    bm = bmesh.new()
    n = _n(n)
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=n, radius1=r, radius2=r if r2 is None else r2, depth=h)
    bevel(bm, bev, seg, 40.0)
    rot = {'z': (0, 0, 0), 'x': (0, 90, 0), 'y': (-90, 0, 0)}[axis]
    return xf(bm, at, rot)


def lathe(profile, n=24, axis='z', at=(0, 0, 0)):
    """profile: [(radius, height), ...] bottom to top; radius 0 at an end closes it with a fan."""
    bm = bmesh.new()
    n = _n(n, 8)
    rings = []
    for r, z in profile:
        if r <= 1e-6:
            rings.append([bm.verts.new((0, 0, z))])
        else:
            rings.append([bm.verts.new((r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n), z)) for k in range(n)])
    for a, b in zip(rings, rings[1:]):
        for k in range(n):
            k2 = (k + 1) % n
            if len(a) == 1 and len(b) == 1:
                continue
            if len(a) == 1:
                bm.faces.new((a[0], b[k], b[k2]))
            elif len(b) == 1:
                bm.faces.new((a[k], a[k2], b[0]))
            else:
                bm.faces.new((a[k], a[k2], b[k2], b[k]))
    if len(rings[0]) > 1:
        bm.faces.new(list(reversed(rings[0])))
    if len(rings[-1]) > 1:
        bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    rot = {'z': (0, 0, 0), 'x': (0, 90, 0), 'y': (-90, 0, 0)}[axis]
    return xf(bm, at, rot)


def fillet(pts, r, seg=4):
    """Round the corners of a closed 2D polygon. r: one radius or one per corner (0 = keep sharp)."""
    n = len(pts)
    if LOW:
        seg = max(2, seg // 2)
    rs = r if isinstance(r, (list, tuple)) else [r] * n
    out = []
    for i in range(n):
        p0, p, p1 = Vector(pts[i - 1]), Vector(pts[i]), Vector(pts[(i + 1) % n])
        if rs[i] <= 0:
            out.append(tuple(p))
            continue
        d0, d1 = (p0 - p), (p1 - p)
        t = min(rs[i], 0.49 * d0.length, 0.49 * d1.length)
        a, b = p + d0.normalized() * t, p + d1.normalized() * t
        for k in range(seg + 1):
            u = k / seg
            out.append(tuple((1 - u) ** 2 * a + 2 * u * (1 - u) * p + u * u * b))
    return out


def prism(pts, d, axis='x', r=0.0, seg=2, at=(0, 0, 0)):
    """Extrude a 2D polygon by d along `axis` (x: pts are (y,z); y: (x,z); z: (x,y)), centred on the axis."""
    bm = bmesh.new()
    mk = {'x': lambda a, b: (-d / 2, a, b), 'y': lambda a, b: (a, -d / 2, b), 'z': lambda a, b: (a, b, -d / 2)}[axis]
    f = bm.faces.new([bm.verts.new(mk(a, b)) for a, b in pts])
    ex = bmesh.ops.extrude_face_region(bm, geom=[f])
    vec = {'x': (d, 0, 0), 'y': (0, d, 0), 'z': (0, 0, d)}[axis]
    bmesh.ops.translate(bm, vec=vec, verts=[g for g in ex['geom'] if isinstance(g, bmesh.types.BMVert)])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bevel(bm, r, seg)
    return xf(bm, at)


def pipe(points, r, n=8, bend=0.6, seg=4, cap=True):
    """Tube along a 3D polyline with rounded bends."""
    P = [Vector(p) for p in points]
    if LOW:
        n, seg = _n(n, 5), 2
    path = [P[0]]
    for i in range(1, len(P) - 1):
        d0, d1 = P[i - 1] - P[i], P[i + 1] - P[i]
        t = min(bend, 0.49 * d0.length, 0.49 * d1.length)
        a, b = P[i] + d0.normalized() * t, P[i] + d1.normalized() * t
        for k in range(seg + 1):
            u = k / seg
            path.append((1 - u) ** 2 * a + 2 * u * (1 - u) * P[i] + u * u * b)
    path.append(P[-1])
    bm = bmesh.new()
    tang = [(path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized() for i in range(len(path))]
    up = Vector((0, 0, 1)) if abs(tang[0].z) < 0.9 else Vector((1, 0, 0))
    nrm = (up - tang[0] * up.dot(tang[0])).normalized()
    rings = []
    for p, t in zip(path, tang):
        nrm = (nrm - t * nrm.dot(t)).normalized()
        bi = t.cross(nrm)
        rings.append([bm.verts.new(p + r * (math.cos(2 * math.pi * k / n) * nrm + math.sin(2 * math.pi * k / n) * bi)) for k in range(n)])
    for a, b in zip(rings, rings[1:]):
        for k in range(n):
            bm.faces.new((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]))
    if cap:
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def join(*bms):
    out = bmesh.new()
    me = bpy.data.meshes.new('tmp')
    for b in bms:
        b.to_mesh(me)
        out.from_mesh(me)
    bpy.data.meshes.remove(me)
    return out


def mirror(bm, axis='y'):
    """The piece plus its mirror image across the plane axis=0."""
    c = bm.copy()
    xf(c, scale={'x': (-1, 1, 1), 'y': (1, -1, 1), 'z': (1, 1, -1)}[axis])
    return join(bm, c)


def paint(bm, mat, pred=None):
    i = MI[mat]
    for f in bm.faces:
        if pred is None or pred(f.calc_center_median(), f.normal):
            f.material_index = i
    return bm


# ---------------------------------------------------------------- the model
class Model:
    def __init__(self, name, lm_num, lm_size=1024, ao_dist=6.0, grid=(4.0, 4.0, 3.5), lines=()):
        self.name, self.lm_num, self.lm_size, self.ao_dist = name, lm_num, lm_size, ao_dist
        self.grid, self.lines = grid, list(lines)
        self.bm = bmesh.new()
        self.part_layer = self.bm.faces.layers.int.new('part')
        self.parts = {}        # number -> (mod file name, Matrix assembly<-part)
        self.extra = []        # (mod file name, stock triangles kept as they are)

    def part(self, num, mod, loc=(0, 0, 0), matrix=None):
        self.parts[num] = (mod, matrix if matrix is not None else Matrix.Translation(loc))

    def add(self, piece, mat=None, part=0):
        if mat is not None:
            paint(piece, mat)
        me = bpy.data.meshes.new('tmp')
        piece.to_mesh(me)
        n0 = len(self.bm.faces)
        self.bm.from_mesh(me)
        bpy.data.meshes.remove(me)
        self.bm.faces.ensure_lookup_table()
        for f in self.bm.faces[n0:]:
            f[self.part_layer] = part
        piece.free()

    # -- shading / bake
    def _bake_material(self, name, pattern, img):
        mat = bpy.data.materials.new('lm_' + name)
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()
        N, L = nt.nodes.new, nt.links.new

        def math_(op, a, b=None, c=None):
            n = N('ShaderNodeMath'); n.operation = op
            for k, v in enumerate((a, b, c)):
                if v is None:
                    continue
                if isinstance(v, (int, float)):
                    n.inputs[k].default_value = v
                else:
                    L(v, n.inputs[k])
            return n.outputs[0]

        geo = N('ShaderNodeNewGeometry')
        tc = N('ShaderNodeTexCoord')
        sep = N('ShaderNodeSeparateXYZ'); L(tc.outputs['Object'], sep.inputs[0])
        nsep = N('ShaderNodeSeparateXYZ'); L(geo.outputs['True Normal'], nsep.inputs[0])
        ao = N('ShaderNodeAmbientOcclusion'); ao.samples = 16; ao.inputs['Distance'].default_value = self.ao_dist
        val = math_('MAXIMUM', math_('POWER', ao.outputs['AO'], 1.25), 0.2)
        pt = geo.outputs['Pointiness']
        edge = math_('MINIMUM', math_('MAXIMUM', math_('MULTIPLY', math_('SUBTRACT', pt, 0.5), 6.0), 0.0), 1.0)
        cav = math_('MINIMUM', math_('MAXIMUM', math_('MULTIPLY', math_('SUBTRACT', 0.5, pt), 4.0), 0.0), 1.0)
        base = 0.86 if pattern != 'glow' else 1.0
        val = math_('MULTIPLY', val, math_('ADD', base, math_('MULTIPLY', edge, 1.0 - base)))
        val = math_('MULTIPLY', val, math_('SUBTRACT', 1.0, math_('MULTIPLY', cav, 0.12)))

        def plane_line(axis, period, offset, width, single=False):
            # 1 on a seam: where the plane axis=offset (+k*period) crosses a surface that is not facing along the axis
            co, no = sep.outputs[axis], nsep.outputs[axis]
            if single:
                d = math_('ABSOLUTE', math_('SUBTRACT', co, offset))
            else:
                fr = math_('FRACT', math_('DIVIDE', math_('SUBTRACT', co, offset), period))
                d = math_('MULTIPLY', math_('ABSOLUTE', math_('SUBTRACT', fr, 0.5)), period)
                d = math_('SUBTRACT', period * 0.5, d)
            on = math_('LESS_THAN', d, width)
            return math_('MULTIPLY', on, math_('LESS_THAN', math_('ABSOLUTE', no), 0.6))

        line = None
        if pattern in ('panel', 'plate'):
            w = 0.045
            per = self.grid if pattern == 'panel' else (2.0, 2.0, 2.0)
            for k in range(3):
                if per[k]:
                    l = plane_line(k, per[k], per[k] * 0.37, w)
                    line = l if line is None else math_('MAXIMUM', line, l)
            for axis, pos in self.lines:
                l = plane_line('xyz'.index(axis), 0, pos, w, single=True)
                line = l if line is None else math_('MAXIMUM', line, l)
        if pattern == 'louver':
            fr = math_('FRACT', math_('DIVIDE', sep.outputs[2], 0.42))
            line = math_('MULTIPLY', math_('LESS_THAN', fr, 0.45), 1.2)
        if line is not None:
            val = math_('MULTIPLY', val, math_('SUBTRACT', 1.0, math_('MULTIPLY', line, 0.42)))
        if pattern != 'glow':
            noise = N('ShaderNodeTexNoise'); noise.inputs['Scale'].default_value = 0.35; noise.inputs['Detail'].default_value = 5.0
            L(tc.outputs['Object'], noise.inputs['Vector'])
            val = math_('MULTIPLY', val, math_('ADD', 0.90, math_('MULTIPLY', noise.outputs[0], 0.16)))
            # grime towards the ground
            g = math_('MINIMUM', math_('MAXIMUM', math_('DIVIDE', math_('ADD', sep.outputs[2], 0.5), 2.5), 0.0), 1.0)
            val = math_('MULTIPLY', val, math_('ADD', 0.80, math_('MULTIPLY', g, 0.20)))
        if name.startswith('glow'):
            val = math_('ADD', 1.0, 0.0)   # lights carry no baked shading
        em = N('ShaderNodeEmission'); L(val, em.inputs['Color'])
        out = N('ShaderNodeOutputMaterial'); L(em.outputs[0], out.inputs['Surface'])
        tex = N('ShaderNodeTexImage'); tex.image = img
        nt.nodes.active = tex
        return mat

    def cull_hidden(self):
        """Drop faces nobody can see: buried inside another (closed) piece, or flat on the underside."""
        from mathutils.bvhtree import BVHTree
        bm = self.bm
        bvh = BVHTree.FromBMesh(bm)
        d = Vector((0.31, 0.52, 0.80)).normalized()

        def inside(p):
            n, o = 0, p
            while n < 64:
                hit = bvh.ray_cast(o, d)
                if hit[0] is None:
                    break
                n += 1
                o = hit[0] + d * 1e-4
            return n % 2 == 1

        dead = []
        for f in bm.faces:
            c = f.calc_center_median()
            if f.normal.z < -0.7 and all(v.co.z < -0.85 for v in f.verts) and c.x < 40.0:
                dead.append(f)
                continue
            pts = [c] + [c.lerp(v.co, 0.85) for v in f.verts]
            if all(inside(p + f.normal * 0.03) for p in pts):
                dead.append(f)
        n = len(dead)
        bmesh.ops.delete(bm, geom=dead, context='FACES')
        print('REMODEL culled %d hidden faces' % n)

    def finish(self, out_dir, bake=True, samples=48):
        scene = bpy.context.scene
        self.cull_hidden()
        for o in list(bpy.data.objects):
            bpy.data.objects.remove(o)
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        obj = bpy.data.objects.new(self.name, me)
        scene.collection.objects.link(obj)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        img = bpy.data.images.new('lm', self.lm_size, self.lm_size, alpha=False, float_buffer=True, is_data=True)
        for name, _, pattern in PALETTE:
            me.materials.append(self._bake_material(name, pattern, img))
        # normals
        me.shade_smooth()
        me.set_sharp_from_angle(angle=math.radians(40.0))
        wn = obj.modifiers.new('wn', 'WEIGHTED_NORMAL'); wn.keep_sharp = True; wn.weight = 60
        bpy.ops.object.modifier_apply(modifier='wn')
        # uv2: unique unwrap
        uv1 = me.uv_layers.new(name='uv1')
        uv2 = me.uv_layers.new(name='lm')
        me.uv_layers.active = uv2
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.0035, area_weight=0.0, correct_aspect=True)
        try:   # nest islands inside concave ones (arches, rings)
            bpy.ops.uv.select_all(action='SELECT')
            bpy.ops.uv.pack_islands(shape_method='CONCAVE', rotate=True, margin=0.0035)
        except Exception as e:
            print('concave pack failed:', e)
        bpy.ops.object.mode_set(mode='OBJECT')
        me = obj.data
        tris_n = sum(len(p.vertices) - 2 for p in me.polygons)
        os.makedirs(os.path.join(out_dir, 'models'), exist_ok=True)
        os.makedirs(os.path.join(out_dir, 'textures', 'objects'), exist_ok=True)
        lm_path = os.path.join(out_dir, 'textures', 'dirty%02d.png' % self.lm_num)
        if bake:
            # ground under the object so the base gets contact shadow
            gm = bpy.data.meshes.new('ground'); gb = bmesh.new()
            bmesh.ops.create_grid(gb, x_segments=1, y_segments=1, size=200.0); gb.to_mesh(gm); gb.free()
            ground = bpy.data.objects.new('ground', gm); ground.location = (0, 0, -0.02)
            scene.collection.objects.link(ground)
            scene.render.engine = 'CYCLES'
            try:
                prefs = bpy.context.preferences.addons['cycles'].preferences
                prefs.compute_device_type = 'OPTIX'
                prefs.get_devices()
                for d in prefs.devices:
                    d.use = d.type == 'OPTIX'
                scene.cycles.device = 'GPU'
            except Exception as e:  # CPU fallback
                print('GPU setup failed:', e)
            scene.cycles.samples = samples
            scene.cycles.use_denoising = False
            scene.render.bake.margin = 8
            scene.render.bake.use_clear = True
            bpy.ops.object.select_all(action='DESELECT')
            obj.select_set(True)
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.bake(type='EMIT')
            n = self.lm_size
            px = img.pixels[:]
            rows = bytearray(n * n)
            for y in range(n):
                src = (n - 1 - y) * n * 4
                rows[y * n:(y + 1) * n] = bytes(max(0, min(255, int(px[src + 4 * x] * 255.0 + 0.5))) for x in range(n))
            write_png(lm_path, n, n, bytes(rows), 1)
            # 64 grey levels: the sampling noise of the bake costs 2.7x in PNG bytes and shows nowhere
            import subprocess
            subprocess.run(['convert', lm_path, '-posterize', '64', '-define', 'png:compression-level=9',
                            '-define', 'png:color-type=0', '-define', 'png:bit-depth=8', '-strip', lm_path], check=False)
            bpy.data.objects.remove(ground)
        write_palette(os.path.join(out_dir, 'textures', 'objects', KIT_TEX))
        # export
        me.calc_loop_triangles()
        part_attr = me.attributes['part'].data
        l1 = me.uv_layers['lm'].data
        cn = me.corner_normals
        tex_raw = KIT_TEX.encode() + b'\0' * (20 - len(KIT_TEX))
        models = {num: cm.Model() for num in self.parts}
        inv = {num: m.inverted() for num, (_, m) in self.parts.items()}
        for lt in me.loop_triangles:
            num = part_attr[lt.polygon_index].value
            im = inv[num]
            r3 = im.to_3x3()
            t = cm.Triangle()
            su, sv = swatch_uv(me.polygons[lt.polygon_index].material_index)
            vs = []
            for li in lt.loops:
                co = im @ me.vertices[me.loops[li].vertex_index].co
                no = (r3 @ cn[li].vector).normalized()
                u, v = l1[li].uv
                # rounded to binary fractions: the files compress about twice as well on the wire
                q = lambda x, k: round(x * k) / k
                vs.append(cm.Vertex((q(co.x, 512), q(co.z, 512), q(co.y, 512)), (q(no.x, 128), q(no.z, 128), q(no.y, 128)),
                                    (su, sv), (q(u, 4096), q(1.0 - v, 4096))))
            t.v = [vs[0], vs[2], vs[1]]
            t.tex_raw = tex_raw
            t.tex_num2 = self.lm_num
            mname = MATS[me.polygons[lt.polygon_index].material_index]
            if mname.startswith('glow'):
                # self-lit: the shader computes min(1, ambient x (light ambient + scene ambient) + diffuse x light),
                # so a large material ambient shows the swatch at full brightness in any light or shadow
                t.ambient = (4.0, 4.0, 4.0, 0.0)
            models[num].triangles.append(t)
        report = []
        for num, (mod, _) in sorted(self.parts.items()):
            for name, tris in self.extra:
                if name == mod:
                    models[num].triangles.extend(tris)
            path = os.path.join(out_dir, 'models', mod)
            cm.write(models[num], path)
            cos = [v.co for t in models[num].triangles for v in t.v]
            bb = ' '.join('%s %.1f..%.1f' % (a, min(c[k] for c in cos), max(c[k] for c in cos)) for k, a in enumerate('xyz')) if cos else ''
            report.append('%s: %d triangles, %d bytes, bbox(engine) %s' % (mod, len(models[num].triangles), os.path.getsize(path), bb))
        if bake:
            report.append('%s: %d bytes' % (os.path.basename(lm_path), os.path.getsize(lm_path)))
        print('\n'.join('REMODEL ' + r for r in report))
        print('REMODEL total %d triangles' % tris_n)
        return report


# ---------------------------------------------------------------- shared kit parts
STOCK_REV = 'f77291b'   # the commit whose models are the stock ones


def stock_special(mod):
    """The stock triangles the engine animates (PART1..3 states: gauges, treads): kept exactly as they are."""
    import subprocess
    data = subprocess.run(['git', '-C', HERE, 'show', '%s:autocolobot/colobot/data/models/%s' % (STOCK_REV, mod)],
                          capture_output=True, check=True).stdout
    return [t for t in cm.read(data).engine_triangles() if t.state & (cm.STATE_PART1 | cm.STATE_PART2 | cm.STATE_PART3)]


def pad(m, ring='yellow', centre='glow_o'):
    """The round platform of the buildings the engine levels the ground for (+1 inside r=7, ramp to r=9)."""
    rad = lambda c: math.hypot(c.x, c.y)
    b = lathe([(9.3, -1.0), (9.3, -0.15), (9.0, 0.05), (7.3, 0.95), (7.0, 1.0), (6.2, 1.0), (3.5, 1.0), (3.1, 1.0), (0, 1.0)], 32)
    paint(b, 'floor')
    paint(b, 'dark', lambda c, n: rad(c) > 8.9)
    paint(b, 'mgrey', lambda c, n: 7.0 < rad(c) <= 8.9)
    paint(b, ring, lambda c, n: 6.2 < rad(c) < 7.0)
    paint(b, centre, lambda c, n: 3.1 < rad(c) < 3.5)
    paint(b, 'dark', lambda c, n: rad(c) < 3.1)
    m.add(b)


def gauge_cage(m, x, z0, z1, part=0):
    """Rings and posts around the stock energy gauge (an octagon of radius 3 from z0 to z1 at (x, 0))."""
    m.add(lathe([(3.7, z0 - 0.5), (3.7, z0 + 0.25), (3.3, z0 + 0.6), (3.05, z0 + 0.6), (3.05, z0 - 0.5)], 24, at=(x, 0, 0)), 'lgrey', part)
    m.add(lathe([(3.05, z1 - 0.6), (3.3, z1 - 0.6), (3.7, z1 - 0.25), (3.7, z1 + 0.5), (3.05, z1 + 0.5)], 24, at=(x, 0, 0)), 'lgrey', part)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        m.add(box(0.5, 0.5, z1 - z0, 0.15, at=(x + 3.35 * math.cos(a), 3.35 * math.sin(a), (z0 + z1) / 2), rot=(0, 0, math.degrees(a))), 'steel', part)


def hazard(m, axis, u0, u1, v0, v1, c, n, t=0.12, swap=False, part=0, mats=('yellow', 'black')):
    """A band of slanted yellow/black stripes in the plane axis=c: long side u0..u1, short side v0..v1 (the two
    coordinates other than `axis`, in x,y,z order; swap=True when the long side is the second of them)."""
    l, h = (u1 - u0) / n, v1 - v0
    for k in range(n):
        a = u0 + k * l
        q = [(a, v0), (a + l, v0), (min(a + l + h, u1) if k == n - 1 else a + l + h, v1), (a + h, v1)]
        if k == n - 1:
            q = [(a, v0), (u1, v0), (u1, v1), (a + h, v1)]
        if k == 0:
            q = [(u0, v0), (a + l, v0), (a + l + h, v1), (u0, v1)]
        if swap:
            q = [(y, x) for x, y in q][::-1]
        at = {'x': (c, 0, 0), 'y': (0, c, 0), 'z': (0, 0, c)}[axis]
        m.add(prism(q, t, axis, at=at), mats[k % 2], part)
