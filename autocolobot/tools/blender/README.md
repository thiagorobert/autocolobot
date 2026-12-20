# Model tools (autocolobot graphics, 2026-12-19)

Everything here works on the engine's **old binary `.mod` format** (revision 1, version 2). It is the only
format the engine loads: `COldModelManager::LoadModel` always reads `ModelFormat::Old`; the text and "new
binary" readers in `src/graphics/model/` are never called for game models.

| File | What |
|---|---|
| `colobot_mod.py` | Reader/writer, no dependencies. Keeps every byte (padding, reserved words, the bytes after a texture name's NUL), so read + write is byte-identical: all 316 stock models (`colobot_mod.py roundtrip colobot/data/models/*.mod`). `info` prints triangles per LOD, textures and states. |
| `io_colobot_mod.py` | Blender import/export built on it (`import_mod`, `export_mod`, `weld`, `drop_stored_normals`). Run inside `blender -b`. `blender -b --python io_colobot_mod.py -- roundtrip <models dir> [<out dir>]` imports and exports every model and compares bytes. |
| `bake_ao.py` | Bakes ambient occlusion into the engine's second texture (numpy ray casting, no Blender). `bake_ao.py <data dir> <overlay dir> [robots] [buildings]` writes `models/*.mod` and `textures/dirty60.png` / `dirty61.png`. |
| `showcase.sh`, `showcase/*.txt` | In-engine screenshots: the native game on a private Xvfb (never `:0`) with a line-up of the duel's objects on the code-battle map. `showcase.sh <overlay dir \| -> <out dir> [robots base far]`. |

## What the format allows (engine constraints)
- A model file is one part. The object code (`src/object/motion/motionvehicle.cpp`, the `auto*.cpp` buildings)
  places parts by number with hard-coded pivots: a part's origin is its pivot, so geometry can change freely
  as long as the origin stays where it is (wheel `lem2w` spins around its origin, the cannon `canon` sits at
  (0, 5.3, 0) on the body, ...). Collision spheres are in the object code, not in the model.
- Axes: left-handed, Y up, +X = front, clockwise front faces. The Blender import maps (x, y, z) -> (x, z, y)
  and reverses the winding.
- LOD: the file holds three copies (0..100, 100..200, 200..1000000); the loader **drops** the medium and low
  ones, so only the 0..100 / 0..1000000 triangles are ever drawn. New geometry needs no LOD copies.
- **Team colour** is a texture recolour, not a material: `CRobotMain::ChangeColor` shifts the hue of every pixel
  within 0.10 of the reference blue (10, 166, 254) in `base1 convert derrick factory lemt roller search drawer
  subm` `.png`, once per team. A model's triangles get the team's copy when their texture is in that list
  (`COldModelManager::ChangeVariant`). So team regions = pixels of that blue hue in those textures; a texture
  with another name gets no team colour without an engine change (two lists).
- **Second texture**: `texNum2` 0 = none, 1 = the level's "dirty" texture (the code battle sets none), n =
  `textures/dirtyNN.png`, sampled with the second UV set and **multiplied** (`ENG_RSTATE_DUAL_BLACK` =
  MODULATE). This is a free light-map channel: `bake_ao.py` uses it. It is switched off by the "dirty" graphics
  setting (`Setup/ObjectDirty=0`), which then simply shows the stock look.
- No normal maps, no per-vertex colour; material colours are per triangle. Triangles with a `PART1..3` state
  are ones the engine animates (track treads' UVs, lights): leave their state and uv1 alone.
- Texture names are at most 19 bytes.

## AO bake (`bake_ao.py`)
Each drawn triangle gets its own chart (a right triangle in a power-of-two cell, 8..64 texels by edge length)
in a 1024x1024 8-bit grey atlas. Per texel: 48 cosine-weighted rays against the part, its neighbours in the
assembled object (wheels under the wheeled body, tracks beside the tracked body, the flyer's feet) and the
ground; occlusion falls off linearly to 3 m (robots) / 7 m (buildings). Output = (1 - occlusion)^1.7, floor 0.22 (the plain 1 - 0.9 x occlusion was too faint at gameplay distance).
Geometry, uv1, textures, states and team colour are untouched; only uv2 and `texNum2` change. ~2 min per atlas
on 4 cores. The WASM packs must ship `textures/dirty60.png` and `dirty61.png` (added to `web/data-manifest.txt`).

Rebuild: `python3 tools/blender/bake_ao.py <stock data dir> <out dir>` then copy `<out dir>/models/*.mod` and
`<out dir>/textures/dirty6?.png` into `colobot/data/`. Bake from the **stock** models (`git show
f77291b:autocolobot/colobot/data/models/<f>`): baking twice is harmless (uv2 is rewritten) but keep one source.

## Blender
Blender 5.3.1 (official tarball, sha256 checked against three mirrors' published `blender-5.3.1.sha256`)
unpacks to `~/.local/opt/blender-5.3.1/`. Use it only as `blender -b`. Cycles sees the RTX 3090 (OptiX and CUDA).

Round-trip proof (2026-12-19, Blender 5.3.1): `blender -b --python io_colobot_mod.py -- roundtrip <stock models>`
-> `316 files, 316 identical, 0 different` (12 s). Identical bytes = the same model in the engine. The edit path
works too: import `canon.mod`, `weld` (510 -> 104 vertices), move a vertex, `export_mod(..., engine_only=True)` ->
the 170 triangles the engine draws.

## Wheel (`make_wheel.py`)
`make_wheel.py <stock lem2w.mod> <out>` replaces the 15-sided cylinder (60 triangles) with a 24-sided lathe:
recessed rim, tyre with rounded shoulders, smooth normals (336 triangles; a wheeled robot has four). Same pivot
(axle, inner face), same size, same regions of `lemt.png`, materials copied from the stock triangles. Generate it
into a staging copy of the stock models **before** `bake_ao.py` (the bake reads the wheel for its own AO and as
the body's occluder):

    cp <stock models>/*.mod stage/models/ && make_wheel.py <stock>/lem2w.mod stage/models/lem2w.mod
    bake_ao.py stage out robots

## Remodel kit (`remodel/`, round 2, 2026-12-20)
New geometry for everything the duel shows, scripted so each object can be rebuilt and tweaked:

    blender -b --python remodel/<object>.py -- <overlay dir>      # ~1.5 min; writes models/*.mod, textures/dirtyNN.png,
                                                                  # textures/objects/ackit.png under <overlay dir>
    showcase.sh <overlay dir> <shots dir> b-<object>              # look at it in the native engine (b-zoom-robots: RES=3840x2160)

Objects: `factory converter energy station derrick research robots items`. Copy the overlay's files into
`colobot/data/` to keep them (the web manifests must list every `dirtyNN.png` and `objects/ackit.png`).

- `kit.py` has the pieces (`box` with rounded edges, `cyl`, `lathe`, `fillet` + `prism`, `pipe`, `bevel`, `mirror`,
  `paint`) and `Model`: `m.part(number, 'file.mod', pivot or matrix)`, `m.add(piece, material, part)`, `m.finish(out)`.
  Coordinates are Blender's (+X front, +Z up, +Y = engine +Z); a part's geometry is modelled where it sits in the
  assembled object and exported relative to its pivot. Parts that move a lot (door slat, dish, wheel, cannon, arm)
  are placed far away in the script so the bake does not burn their shadow into their neighbours.
- Materials are swatches of one 256x256 palette texture, `ackit.png` (`PALETTE` in `kit.py`). `team` / `team_dk` are
  the engine's reference blue: the engine recolours them per team **because `ackit.png` is in its two recolour
  lists** (`oldmodelmanager.cpp` `ChangeVariant`, `robotmain.cpp` `ChangeColor`). Every other swatch must stay
  neutral or warm (hue outside 166..238 degrees), or it is recoloured too.
- All shading detail is in the second texture (multiplied in by the engine): Cycles bakes ambient occlusion x edge
  highlight x panel lines (`grid=` / `lines=` of the `Model`) x louvers x grime into `dirtyNN.png` over a unique
  unwrap. Numbers in use: 60, 61 (round 1), 62 factory, 63 converter, 64 plant, 65 station, 66 research, 67 derrick,
  68 robots, 69 items.
- `glow*` swatches are self-lit: their triangles get material ambient 4 (the fragment shader clamps
  ambient x (light + scene ambient) + diffuse x light to 1, so they show at full brightness in shade) and no baked
  shading. `hazard()` lays a band of slanted yellow/black stripes.
- Triangles the engine animates (energy gauges, tread bands: `PART1..3` states) are taken unchanged from the stock
  models in git (`stock_special`), so new geometry has to leave them visible.
- `KIT_DETAIL=low` in the environment builds the same objects with about 45 % of the triangles.
- Hidden faces (inside another closed piece, or flat on the underside) are dropped before unwrapping; pieces must be
  closed solids for that test.
