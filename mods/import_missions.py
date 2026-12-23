#!/usr/bin/env python3
"""Bring a chapter of replacement missions (a mod's levels/missions/chapterNNN) into the repo as a chapter of custom
levels (mods/packs/<pack>/levels/custom/<name>), so the game page can offer it without replacing the stock missions.

  import_missions.py <source chapter dir> <destination dir>

Changes made to the source, all recorded in the pack's NOTICE: the directory's place and name (the levels name their
files with %lvl% and %chap%, which the engine resolves for custom levels too); .bmp pictures stored as .png (lossless)
and the texts' references renamed to match (the web engine reads PNG only); music files (*.ogg) left out and the
levels' Audio lines with them (size: the web page has its own music). Nothing else is touched.
"""
import io, os, re, sys
from PIL import Image

src, dst = sys.argv[1:3]
n = {'files': 0, 'bmp': 0, 'ogg': 0, 'audio': 0}
for d, dirs, names in os.walk(src):
    dirs.sort()
    for name in sorted(names):
        p = os.path.join(d, name)
        rel = os.path.relpath(p, src)
        low = name.lower()
        if low.endswith('.ogg') or low in ('thumbs.db',):
            n['ogg'] += low.endswith('.ogg')
            continue
        data = open(p, 'rb').read()
        if low.endswith('.bmp'):
            buf = io.BytesIO()
            Image.open(io.BytesIO(data)).save(buf, 'PNG', optimize=True)
            data, rel = buf.getvalue(), rel[:-4] + '.png'
            n['bmp'] += 1
        elif low.endswith('.txt'):
            data = re.sub(rb'\.bmp\b', b'.png', data, flags=re.I)
            if low == 'scene.txt':
                data, k = re.subn(rb'(?m)^[ \t]*Audio\b[^\r\n]*%chap%[^\r\n]*\.ogg[^\r\n]*\r?\n', b'', data)
                n['audio'] += k
        out = os.path.join(dst, rel)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, 'wb') as f:
            f.write(data)
        n['files'] += 1
print('%s -> %s: %d files, %d .bmp stored as .png, %d .ogg left out, %d Audio lines removed' % (src, dst, n['files'], n['bmp'], n['ogg'], n['audio']))
