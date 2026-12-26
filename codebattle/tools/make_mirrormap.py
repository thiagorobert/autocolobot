#!/usr/bin/env python3
"""Write the short duel map as its own mirror image: rules/level004/ (relief.png, scene.txt), the rule `mirrormap`.

The stock code-battle map (levels/battles/relief.png, the duel's short map) mirrors itself across the river only
roughly: the river bed and both banks differ by up to 1 m between Blue's half and Red's (README, round 50). Here
Blue's half (y < 0) of the relief is copied onto Red's (y > 0), pixel for pixel; the row y = 0 and Blue's half stay as
they are. Nothing else changes: the scene is level004's own with the stock common file written out (as level005 does)
and the relief taken from the level's folder. tools/install_cb.sh puts the two files over level004 when COLOBOT_RULES
names `mirrormap`.

The resource map stays the stock one, on purpose. It looks lopsided (Titanium spots at y = -60 and +55, power under
y = -90..-30 and +25..+85), but the engine reads it by cutting a position down to a pixel, so those are the two
halves' matching places: both derricks, at y = -57.5 and +57.5, stand on their spot. A mirrored resource map (tried
first) leaves Red's derrick beside its spot, and Red gets no ore.

usage: make_mirrormap.py [--data <colobot data dir>] <out dir>
"""
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = '/workspace/autocolobot-runtime/install/share/games/colobot'
a = sys.argv[1:]
if a[:1] == ['--data']:
    DATA = a[1]
    a = a[2:]
OUT = a[0]
os.makedirs(OUT, exist_ok=True)
B = os.path.join(DATA, 'levels', 'battles')
changed = {}
for name in ('relief.png',):
    im = Image.open(os.path.join(B, name))
    W, H = im.size
    assert (W, H) == (161, 161), (name, W, H)
    px = im.load()
    n = 0
    for r in range(H // 2):                      # rows from +y (north) down: row r is y = 400 - 5 r, row 160 - r is -y
        for x in range(W):
            if px[x, r] != px[x, H - 1 - r]:
                n += 1
                px[x, r] = px[x, H - 1 - r]
    im.save(os.path.join(OUT, name), optimize=True)
    changed[name] = n
common = open(os.path.join(B, 'level_common.txt'), encoding='latin-1').read()
assert 'TerrainRelief image="%cat%/relief.png"' in common
common = common.replace('TerrainRelief image="%cat%/relief.png"', 'TerrainRelief image="%lvl%/relief.png"')
scene = open(os.path.join(HERE, '..', 'level', 'levels', 'battles', 'chapter001', 'level004', 'scene.txt'), encoding='latin-1').read()
inc = '#Include file="%cat%/level_common.txt"'
assert scene.count(inc) == 1
note = ('// (round 50, rule mirrormap) The stock common file (levels/battles/level_common.txt) line for line, but for the\n'
        '// relief, which is this folder\'s: Blue\'s half copied onto Red\'s (tools/make_mirrormap.py).\n')
open(os.path.join(OUT, 'scene.txt'), 'w', encoding='latin-1').write(scene.replace(inc, note + common.rstrip('\n')))
print('pixels of Red\'s half changed:', changed)
