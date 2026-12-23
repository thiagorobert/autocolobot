#!/usr/bin/env python3
"""Contact sheets of a planet tour (tour.mjs): one sheet per chapter, a row per level:
desktop base, far, sky, then the phone window's base, far, sky; under each row the level, fps and errors.

  tour-sheet.py <tour dir> [<other tour dir>] [--out <dir>] [--width 400] [--groups missions1,exercises3]

With a second tour dir the rows alternate (first, then second: before / after)."""
import json, os, re, sys
from PIL import Image, ImageDraw

a = sys.argv[1:]
opt = {}
while '--out' in a or '--width' in a or '--groups' in a:
    for k in ('--out', '--width', '--groups'):
        if k in a:
            i = a.index(k); opt[k] = a[i + 1]; del a[i:i + 2]
dirs = a
out = opt.get('--out', os.path.join(dirs[-1], 'sheets')); W = int(opt.get('--width', 400))
os.makedirs(out, exist_ok=True)
tours = [json.load(open(os.path.join(d, 'tour.json'))) for d in dirs]
scenes = sorted(set().union(*[t.keys() for t in tours]))
groups = {}
for s in scenes:
    m = re.match(r'([a-z]+)(\d)(\d\d)$', s)
    groups.setdefault(m.group(1) + m.group(2), []).append(s)
want = opt.get('--groups', '').split(',') if '--groups' in opt else None
H = W * 9 // 16
for g, ss in sorted(groups.items()):
    if want and g not in want: continue
    rows = [(s, k) for s in ss for k in range(len(dirs))]
    sheet = Image.new('RGB', (6 * (W + 4), len(rows) * (H + 22)), (24, 24, 24)); dr = ImageDraw.Draw(sheet)
    for r, (s, k) in enumerate(rows):
        y = r * (H + 22); col = 0; notes = []
        for win in ('desktop', 'phone'):
            e = tours[k].get(s, {}).get(win, {})
            for v in ('base', 'far', 'sky'):
                f = os.path.join(dirs[k], win, '%s-%s.png' % (s, v))
                try:
                    im = Image.open(f).convert('RGB')
                    if win == 'desktop': im = im.crop((0, 60 * im.size[1] // 1140, im.size[0], im.size[1]))   # the page's bar
                    im = im.resize((W, H), Image.LANCZOS)
                except Exception:
                    im = Image.new('RGB', (W, H), (70, 0, 0))
                sheet.paste(im, (col * (W + 4), y)); col += 1
            if 'error' in e: notes.append('%s ERROR %s' % (win, e['error'][:60]))
            elif e: notes.append('%s: look %s rung %s %s fps %s (>33 ms: %s) errors %s%s' % (win, e.get('look'), e.get('rung'), e.get('size'), e['fps']['fps'], e['fps']['over33'],
                                 e.get('errors'), ' OTHER: ' + '; '.join(e['otherErrors'])[:90] if e.get('otherErrors') else ''))
        dr.text((4, y + H + 4), '%s%s   %s' % (s, ' [%s]' % os.path.basename(dirs[k].rstrip('/')) if len(dirs) > 1 else '', '   |   '.join(notes)), fill=(230, 230, 230))
    sheet.save(os.path.join(out, g + '.jpg'), quality=86)
    print(os.path.join(out, g + '.jpg'), len(rows), 'rows')
