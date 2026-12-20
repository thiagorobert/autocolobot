"""Blender import/export for Colobot's old binary model format (.mod).

Use it from scripts run with `blender -b --python <script>`:

    import sys; sys.path.insert(0, '<repo>/autocolobot/tools/blender')
    import io_colobot_mod as cm
    objs = cm.import_mod('/path/lem1w.mod')          # one mesh object per LOD range
    cm.export_mod(objs, '/path/out/lem1w.mod')       # byte-identical if nothing was edited

or as a command (round-trip proof):

    blender -b --python io_colobot_mod.py -- roundtrip <models dir> [<out dir>]

Conventions
- Colobot: left-handed, Y up, clockwise front faces. Blender: right-handed, Z up, counter-clockwise.
  Import maps (x, y, z) -> (x, z, y) and reverses each triangle's winding; export undoes both.
  The picture is the same in both programs (model +X = the robot's front).
- One mesh object per LOD range in the file, named `<file>` (the triangles the engine draws:
  LOD 0..100 and 0..1000000) and `<file>.lod100` / `<file>.lod200` (medium/low: the engine's loader
  drops them, they are kept only so that the file round-trips; `export_mod(..., engine_only=True)`
  leaves them out).
- Every triangle is its own face with its own three vertices (no welding), in file order, so
  nothing is lost. `weld(obj)` merges vertices for editing; the export does not need it.
- Per face: a Blender material per distinct Colobot material (diffuse/ambient/specular/emissive/
  power, texture name, state, second-texture number, raw bytes), held in the material's custom
  properties (`colobot_*`). Faces of new geometry just need one of those materials (or a copy with
  the properties changed).
- Per corner: UV maps `uv1` (texture) and `uv2` (the "dirty" second texture), and the file's normal in
  the corner attribute `colobot_normal` (with the file's position in `colobot_co`). On export a
  corner's stored normal is written while its vertex is still where the file had it; a moved vertex
  or a new face gets Blender's corner normal. After changing only the shading (smooth/sharp, custom
  normals) call `drop_stored_normals(obj)` so that Blender's normals are written everywhere.
- V is flipped for Blender (v' = 1 - v) and flipped back on export (exact for the values it read, as
  the original v is kept in the corner attributes `colobot_uv1` / `colobot_uv2` and reused while the UV map
  still agrees).
"""
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import colobot_mod as cmod  # noqa: E402

MAT_FIELDS = ('diffuse', 'ambient', 'specular', 'emissive', 'power', 'tex_raw', 'state', 'tex_num2',
              'used', 'selected', 'pad', 'reserved')
EPS = 1e-3


def _lod_suffix(lod):
    if lod in (cmod.LOD_HIGH, cmod.LOD_CONSTANT):
        return ''
    return '.lod%g' % lod[0] if lod[1] in (200.0, 1000000.0) else '.lod%g_%g' % lod


def _material_for(tri, cache, texture_dir):
    key = tri.material_key()
    mat = cache.get(key)
    if mat is not None:
        return mat
    mat = bpy.data.materials.new('cb_%s_%d' % (tri.tex.replace('.png', '') or 'notex', len(cache)))
    mat['colobot_diffuse'] = list(tri.diffuse)
    mat['colobot_ambient'] = list(tri.ambient)
    mat['colobot_specular'] = list(tri.specular)
    mat['colobot_emissive'] = list(tri.emissive)
    mat['colobot_power'] = tri.power
    mat['colobot_tex'] = tri.tex
    mat['colobot_tex_raw'] = tri.tex_raw.hex()
    mat['colobot_state'] = tri.state
    mat['colobot_tex_num2'] = tri.tex_num2
    mat['colobot_used'] = tri.used
    mat['colobot_selected'] = tri.selected
    mat['colobot_pad'] = tri.pad.hex()
    mat['colobot_reserved'] = list(tri.reserved)
    # exact float32 bits of the colours (custom float properties are doubles, which hold them exactly)
    mat.diffuse_color = (tri.diffuse[0], tri.diffuse[1], tri.diffuse[2], 1.0)
    mat.use_nodes = True
    bsdf = next((n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    if bsdf is not None:
        bsdf.inputs['Base Color'].default_value = (tri.diffuse[0], tri.diffuse[1], tri.diffuse[2], 1.0)
        bsdf.inputs['Roughness'].default_value = 0.6
        tex = tri.tex.replace('.bmp', '.png').replace('.tga', '.png')
        if tex and texture_dir:
            path = None
            for sub in ('objects', ''):
                p = os.path.join(texture_dir, sub, tex)
                if os.path.exists(p):
                    path = p
                    break
            if path:
                node = mat.node_tree.nodes.new('ShaderNodeTexImage')
                node.image = bpy.data.images.load(path, check_existing=True)
                node.name = 'colobot_tex1'
                mat.node_tree.links.new(node.outputs['Color'], bsdf.inputs['Base Color'])
    cache[key] = mat
    return mat


def import_mod(path, texture_dir=None, collection=None, name=None, mat_cache=None):
    """Import a .mod file. Returns the list of created objects (engine-visible LOD first)."""
    model = cmod.read(path)
    base = name or os.path.splitext(os.path.basename(path))[0]
    collection = collection or bpy.context.scene.collection
    cache = mat_cache if mat_cache is not None else {}
    groups = {}
    for i, t in enumerate(model.triangles):
        groups.setdefault(_lod_suffix(t.lod), []).append((i, t))
    objs = []
    for suffix in sorted(groups):
        tris = groups[suffix]
        n = len(tris)
        mesh = bpy.data.meshes.new(base + suffix)
        mesh.vertices.add(n * 3)
        mesh.loops.add(n * 3)
        mesh.polygons.add(n)
        co, order, nor, uv1, uv2, ruv1, ruv2, midx, findex, lodmin, lodmax = [], [], [], [], [], [], [], [], [], [], []
        mats = []
        for k, (i, t) in enumerate(tris):
            for v in t.v:
                co.extend((v.co[0], v.co[2], v.co[1]))
            # loops in Blender order p1, p3, p2
            for c in (0, 2, 1):
                v = t.v[c]
                order.append(k * 3 + c)
                nor.extend((v.no[0], v.no[2], v.no[1]))
                uv1.extend((v.uv1[0], 1.0 - v.uv1[1]))
                uv2.extend((v.uv2[0], 1.0 - v.uv2[1]))
                ruv1.extend(v.uv1)
                ruv2.extend(v.uv2)
            mat = _material_for(t, cache, texture_dir)
            if mat not in mats:
                mats.append(mat)
            midx.append(mats.index(mat))
            findex.append(i)
            lodmin.append(t.min)
            lodmax.append(t.max)
        mesh.vertices.foreach_set('co', co)
        mesh.loops.foreach_set('vertex_index', order)
        mesh.polygons.foreach_set('loop_start', [k * 3 for k in range(n)])
        mesh.polygons.foreach_set('loop_total', [3] * n)
        for m in mats:
            mesh.materials.append(m)
        mesh.polygons.foreach_set('material_index', midx)
        mesh.update(calc_edges=True)
        mesh.uv_layers.new(name='uv1').data.foreach_set('uv', uv1)
        mesh.uv_layers.new(name='uv2').data.foreach_set('uv', uv2)
        mesh.attributes.new('colobot_normal', 'FLOAT_VECTOR', 'CORNER').data.foreach_set('vector', nor)
        mesh.attributes.new('colobot_co', 'FLOAT_VECTOR', 'CORNER').data.foreach_set(
            'vector', [co[v * 3 + a] for v in order for a in range(3)])
        mesh.attributes.new('colobot_uv1', 'FLOAT2', 'CORNER').data.foreach_set('vector', ruv1)
        mesh.attributes.new('colobot_uv2', 'FLOAT2', 'CORNER').data.foreach_set('vector', ruv2)
        mesh.attributes.new('colobot_index', 'INT', 'FACE').data.foreach_set('value', findex)
        mesh.attributes.new('colobot_lod_min', 'FLOAT', 'FACE').data.foreach_set('value', lodmin)
        mesh.attributes.new('colobot_lod_max', 'FLOAT', 'FACE').data.foreach_set('value', lodmax)
        # show the file's shading: custom split normals (normalized by Blender; the raw ones stay in the attribute)
        try:
            import mathutils
            cn = []
            for j in range(n * 3):
                v = mathutils.Vector(nor[j * 3:j * 3 + 3])
                cn.append(v.normalized() if v.length > 1e-6 else mathutils.Vector((0, 0, 1)))
            mesh.polygons.foreach_set('use_smooth', [True] * n)
            mesh.normals_split_custom_set(cn)
        except Exception as e:  # shading only; the data is safe in the attribute
            print('colobot: custom normals not set (%s)' % e)
        mesh['colobot_header'] = [model.revision, model.version] + list(model.reserved)
        obj = bpy.data.objects.new(base + suffix, mesh)
        obj['colobot_file'] = os.path.basename(path)
        collection.objects.link(obj)
        objs.append(obj)
    objs.sort(key=lambda o: o.name)
    return objs


def weld(obj, dist=1e-5):
    """Merge coincident vertices (for editing). Corner data (normals, UVs) is per corner and survives."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=dist)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def drop_stored_normals(obj):
    """Forget the file's normals: the export then writes Blender's corner normals."""
    for name in ('colobot_normal', 'colobot_co'):
        a = obj.data.attributes.get(name)
        if a is not None:
            obj.data.attributes.remove(a)


def _tri_from_material(mat):
    t = cmod.Triangle()
    if mat is None or 'colobot_tex' not in mat:
        return t
    t.diffuse = tuple(mat['colobot_diffuse'])
    t.ambient = tuple(mat['colobot_ambient'])
    t.specular = tuple(mat['colobot_specular'])
    t.emissive = tuple(mat.get('colobot_emissive', (0, 0, 0, 0)))
    t.power = mat.get('colobot_power', 0.0)
    raw = bytes.fromhex(mat.get('colobot_tex_raw', ''))
    name = mat['colobot_tex']
    if len(raw) == 20 and raw.split(b'\0', 1)[0].decode('latin-1') == name:
        t.tex_raw = raw
    else:
        t.tex = name
    t.state = int(mat.get('colobot_state', 0))
    t.tex_num2 = int(mat.get('colobot_tex_num2', 0))
    t.used = int(mat.get('colobot_used', 1))
    t.selected = int(mat.get('colobot_selected', 0))
    t.pad = bytes.fromhex(mat.get('colobot_pad', '0000'))
    t.reserved = tuple(mat.get('colobot_reserved', (0, 0, 0)))
    return t


def _f32(x):
    import struct
    return struct.unpack('<f', struct.pack('<f', x))[0]


def mesh_triangles(obj, default_lod=cmod.LOD_CONSTANT, apply_modifiers=True):
    """The object's faces as colobot_mod.Triangle objects (n-gons are triangulated)."""
    deps = bpy.context.evaluated_depsgraph_get()
    src = obj.evaluated_get(deps) if apply_modifiers else obj
    mesh = src.to_mesh()
    mesh.calc_loop_triangles()
    world = obj.matrix_world
    identity = all(abs(world[i][j] - (1.0 if i == j else 0.0)) < 1e-9 for i in range(4) for j in range(4))
    nmat = world.to_3x3().inverted_safe().transposed()
    uv1 = mesh.uv_layers.get('uv1') or (mesh.uv_layers[0] if mesh.uv_layers else None)
    uv2 = mesh.uv_layers.get('uv2')
    a_no = mesh.attributes.get('colobot_normal')
    a_co = mesh.attributes.get('colobot_co')
    a_uv1 = mesh.attributes.get('colobot_uv1')
    a_uv2 = mesh.attributes.get('colobot_uv2')
    a_idx = mesh.attributes.get('colobot_index')
    a_min = mesh.attributes.get('colobot_lod_min')
    a_max = mesh.attributes.get('colobot_lod_max')
    corner_normals = mesh.corner_normals
    mats = [slot.material for slot in obj.material_slots]
    proto = {}
    out = []
    for lt in mesh.loop_triangles:
        p = lt.polygon_index
        poly = mesh.polygons[p]
        mat = mats[poly.material_index] if poly.material_index < len(mats) else None
        if mat not in proto:
            proto[mat] = _tri_from_material(mat)
        t = proto[mat].copy()
        if a_min is not None and a_max is not None and (a_min.data[p].value, a_max.data[p].value) != (0.0, 0.0):
            t.min, t.max = a_min.data[p].value, a_max.data[p].value
        else:
            t.min, t.max = default_lod
        loops = lt.loops
        # Blender order (a, b, c) -> Colobot (a, c, b)
        for slot, li in zip((0, 2, 1), loops):
            vi = mesh.loops[li].vertex_index
            co = mesh.vertices[vi].co
            if not identity:
                co = world @ co
            bn = corner_normals[li].vector
            if not identity:
                bn = (nmat @ bn).normalized()
            no = (bn[0], bn[2], bn[1])
            if a_no is not None and a_co is not None and identity:
                oc = a_co.data[li].vector
                if oc[0] == co[0] and oc[1] == co[1] and oc[2] == co[2]:
                    r = a_no.data[li].vector
                    no = (r[0], r[2], r[1])
            u1 = (0.0, 0.0)
            if uv1 is not None:
                b = uv1.data[li].uv
                u1 = (b[0], 1.0 - b[1])
                if a_uv1 is not None:
                    r = a_uv1.data[li].vector
                    if abs(r[0] - u1[0]) < 1e-5 and abs(r[1] - u1[1]) < 1e-5:
                        u1 = (r[0], r[1])
            u2 = (0.0, 0.0)
            if uv2 is not None:
                b = uv2.data[li].uv
                u2 = (b[0], 1.0 - b[1])
                if a_uv2 is not None:
                    r = a_uv2.data[li].vector
                    if abs(r[0] - u2[0]) < 1e-5 and abs(r[1] - u2[1]) < 1e-5:
                        u2 = (r[0], r[1])
            t.v[slot] = cmod.Vertex((_f32(co[0]), _f32(co[2]), _f32(co[1])),
                                    tuple(_f32(x) for x in no),
                                    tuple(_f32(x) for x in u1), tuple(_f32(x) for x in u2))
        order = a_idx.data[p].value if a_idx is not None else -1
        out.append((order, t))
    src.to_mesh_clear()
    return out


def export_mod(objs, path, engine_only=False, default_lod=cmod.LOD_CONSTANT):
    """Write the objects' triangles as one .mod. Faces keep their file order (`colobot_index`);
    new faces (index < 0 or duplicated) go after them."""
    if not isinstance(objs, (list, tuple)):
        objs = [objs]
    model = cmod.Model()
    hdr = None
    tris = []
    for o in objs:
        if hdr is None and 'colobot_header' in o.data:
            hdr = list(o.data['colobot_header'])
        tris.extend(mesh_triangles(o, default_lod))
    if hdr:
        model.revision, model.version, model.reserved = hdr[0], hdr[1], tuple(hdr[2:12])
    seen = set()
    keyed, extra = [], []
    for order, t in tris:
        if engine_only and not t.engine_visible:
            continue
        if order >= 0 and order not in seen:
            seen.add(order)
            keyed.append((order, t))
        else:
            extra.append(t)
    keyed.sort(key=lambda x: x[0])
    model.triangles = [t for _, t in keyed] + extra
    cmod.write(model, path)
    return model


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def _main(argv):
    if not argv or argv[0] != 'roundtrip':
        print(__doc__)
        return 2
    src = argv[1]
    out = argv[2] if len(argv) > 2 else None
    files = sorted(f for f in os.listdir(src) if f.endswith('.mod')) if os.path.isdir(src) else [os.path.basename(src)]
    if not os.path.isdir(src):
        src = os.path.dirname(src)
    if out:
        os.makedirs(out, exist_ok=True)
    bad = 0
    import tempfile
    tmp = tempfile.mkdtemp()
    for f in files:
        clear_scene()
        objs = import_mod(os.path.join(src, f))
        dst = os.path.join(out or tmp, f)
        export_mod(objs, dst)
        same = open(dst, 'rb').read() == open(os.path.join(src, f), 'rb').read()
        bad += not same
        if not same:
            print('DIFF %s' % f)
    print('roundtrip through Blender %s: %d files, %d identical, %d different' %
          (bpy.app.version_string, len(files), len(files) - bad, bad))
    return 1 if bad else 0


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    rc = _main(args)
    if rc:
        sys.exit(rc)
