#!/usr/bin/env python3
"""Shrink the big opaque textures of a staged web data pack (the duel's): 256-colour palette PNGs.

    opt_textures.py <staged data dir> [--min-bytes 60000]

PNG is already compressed, so brotli gains nothing on it, and the textures are most of the pack on the wire. Every
RGB (no alpha) PNG under textures/ of at least --min-bytes becomes a 256-colour palette PNG (median cut,
Floyd-Steinberg dither) when that is smaller; mean absolute error 0.1-2.5 of 255 on the stock textures. Left alone:
textures with alpha, greyscale ones (the baked light maps), and the effect sheets (effect*.png, lens*.png: additive
glows, where 256 colours would band). The source files in the repo are not touched. Needs Pillow; without it the
step is skipped (the pack is then ~2.9 MB larger on the wire).
"""
import io
import os
import sys

SKIP_PREFIXES = ('effect', 'lens')


def main():
    data = sys.argv[1]
    min_bytes = int(sys.argv[sys.argv.index('--min-bytes') + 1]) if '--min-bytes' in sys.argv else 60000
    try:
        from PIL import Image
    except ImportError:
        print('   opt_textures: Pillow not installed, textures left as they are', file=sys.stderr)
        return
    before = after = count = 0
    root = os.path.join(data, 'textures')
    for d, _, names in sorted(os.walk(root)):
        for name in sorted(names):
            path = os.path.join(d, name)
            size = os.path.getsize(path)
            if not name.endswith('.png') or name.startswith(SKIP_PREFIXES) or size < min_bytes:
                continue
            im = Image.open(path)
            if im.mode != 'RGB':
                continue
            q = im.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
            buf = io.BytesIO()
            q.save(buf, 'PNG', optimize=True)
            if buf.tell() >= size:
                continue
            with open(path, 'wb') as f:
                f.write(buf.getvalue())
            before += size
            after += buf.tell()
            count += 1
    print('   opt_textures: %d textures to 256 colours, %.2f -> %.2f MB' % (count, before / 1e6, after / 1e6))


if __name__ == '__main__':
    main()
