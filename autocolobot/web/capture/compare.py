#!/usr/bin/env python3
"""Side-by-side (or stacked) comparison image of two captures, for judging a hill-climb step.

  compare.py <before dir> <after dir> <out dir> [--scale 0.5] [--stack]

For every PNG in both dirs: <out>/<name>.png with before on the left (or top) and after on the right (bottom),
labelled. Needs Pillow."""
import os
import sys

from PIL import Image, ImageDraw


def main():
    a, b, out = sys.argv[1:4]
    scale = float(sys.argv[sys.argv.index('--scale') + 1]) if '--scale' in sys.argv else 0.5
    stack = '--stack' in sys.argv
    os.makedirs(out, exist_ok=True)
    for name in sorted(set(os.listdir(a)) & set(os.listdir(b))):
        if not name.endswith('.png'):
            continue
        ia, ib = Image.open(os.path.join(a, name)).convert('RGB'), Image.open(os.path.join(b, name)).convert('RGB')
        size = (int(ia.width * scale), int(ia.height * scale))
        ia, ib = ia.resize(size, Image.LANCZOS), ib.resize(size, Image.LANCZOS)
        img = Image.new('RGB', (size[0], size[1] * 2 + 4) if stack else (size[0] * 2 + 4, size[1]), (255, 0, 255))
        img.paste(ia, (0, 0))
        img.paste(ib, (0, size[1] + 4) if stack else (size[0] + 4, 0))
        d = ImageDraw.Draw(img)
        for text, pos in (('before', (6, 4)), ('after', (6, size[1] + 8) if stack else (size[0] + 10, 4))):
            d.rectangle([pos[0] - 3, pos[1] - 2, pos[0] + 48, pos[1] + 12], fill=(0, 0, 0))
            d.text(pos, text, fill=(255, 255, 255))
        img.save(os.path.join(out, name))
        print(os.path.join(out, name))


if __name__ == '__main__':
    main()
