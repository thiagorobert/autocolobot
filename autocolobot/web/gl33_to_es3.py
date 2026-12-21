#!/usr/bin/env python3
"""Convert the engine's GL 3.3 shaders (GLSL 330 core) to GLSL ES 3.00 for WebGL 2.

    gl33_to_es3.py <src_dir> <out_dir>

Mechanical, verified to compile and link in WebGL 2 (result-01, experiment E2):
  - `#version 300 es` must be the very first line (WebGL 2 reads it there), so the license
    comment and the old version line go;
  - default precisions (ES fragment shaders have none for float);
  - `in/out VertexData { ... } data;` interface blocks are not allowed between ES 3.00 stages,
    so they become plain varyings `data_<member>`, and `data.<member>` uses follow.
The engine loads shaders/gl33/*.glsl from the data dir, so the web data pack ships the
converted files under that same name; the engine source is unchanged.
"""
import pathlib
import re
import sys

HEADER = ("#version 300 es\n"
          "precision highp float;\n"
          "precision highp int;\n"
          "precision highp sampler2DShadow;\n")
BLOCK = re.compile(r'\b(in|out)\s+VertexData\s*\{([^}]*)\}\s*(\w+)\s*;', re.S)


def flatten(m):
    qualifier, body, instance = m.group(1), m.group(2), m.group(3)
    lines = []
    for decl in (d.strip() for d in body.split(';')):
        if decl:
            typ, name = decl.rsplit(None, 1)
            # an interpolation qualifier goes before in / out in ES 3.00 ("centroid out vec2 x;")
            interp = re.search(r'\b(centroid|flat|smooth)\s+(?=\w+$)', typ)
            if interp:
                typ = typ[:interp.start()] + typ[interp.end():]
                lines.append(f"{interp.group(1)} {qualifier} {typ} {instance}_{name};")
            else:
                lines.append(f"{qualifier} {typ} {instance}_{name};")
    return "\n".join(lines)


def convert(src):
    s = re.sub(r'/\*.*?\*/', '', src, count=1, flags=re.S)  # license header
    s = s.replace('#version 330 core', '')
    instances = [m.group(3) for m in BLOCK.finditer(s)]
    s = BLOCK.sub(flatten, s)
    for inst in set(instances):
        s = re.sub(r'\b%s\.(\w+)' % re.escape(inst), r'%s_\1' % inst, s)
    return HEADER + s.strip() + "\n"


def main():
    src_dir, out_dir = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    out_dir.mkdir(parents=True, exist_ok=True)
    names = []
    for p in sorted(src_dir.glob('*.glsl')):
        (out_dir / p.name).write_text(convert(p.read_text()))
        names.append(p.name)
    if not names:
        sys.exit(f"no .glsl files in {src_dir}")
    print("gl33_to_es3: converted", " ".join(names))


if __name__ == '__main__':
    main()
