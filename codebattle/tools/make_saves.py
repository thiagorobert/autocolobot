#!/usr/bin/env python3
"""Write the code-battle saves (data.sav) for levels/battles/chapter001/level004.

Every autocolobot game loads savegame/thiago/saveTropica3/data.sav (app/controller.cpp); its Mission
line selects the scene and its CreateObject lines are the whole world (with a save, the scene's own
CreateObject lines are skipped: robotmain.cpp "CreateObject && m_sceneReadPath.empty()").

Variants (saves/<start>-<sides>/data.sav):
  start  stock : exactly the stock "Code battle - vs other player" start per team: a WheeledGrabber
                 (with a PowerCell), a Titanium in front of it, a neutral indestructible Derrick on the
                 team's TitaniumSpot (levels/battles/chapter001/level003/scene.txt)
         quick : stock + a pre-built Converter, BotFactory and PowerStation per team, 2 more Titanium and
                 a spare PowerCell (first armed units after ~1 game-min instead of ~4)
  sides  A1    : team 1 (Blue, south) runs strategy A (cb_a_base.txt), team 2 (Red, north) strategy B
         B1    : swapped (for fairness: the map is only roughly mirror-symmetric)
         XY    : (12-12, brief-12) any other pairing: team 1 runs strategy X, team 2 strategy Y, with
                 A = Blitz (cb_a_base.txt), B = Hawk (cb_b_base.txt), C = Thieves (cb_c_base.txt); written:
                 CA, AC (Thieves vs Blitz) and CB, BC (Thieves vs Hawk). A1 = AB and B1 = BA keep their names.

Fixed objects keep the saved height (robotmain IOReadObject), so their y is the terrain height from the
stock battle heightmap levels/battles/relief.png: 161 x 161 px, 5 CBOT m per px over -400..+400,
rows from +y (north) down, height = (255 - mean(R,G,B)) / 4 (CTerrain::LoadRelief), bilinear.
Units get the same y (the engine grounds them anyway). CBOT x,y = save x,z; save y = altitude.

usage: make_saves.py [--relief <relief.png>] <out dir>
"""
import math
import os
import sys

from PIL import Image

RELIEF = '/workspace/autocolobot-runtime/install/share/games/colobot/levels/battles/relief.png'
args = sys.argv[1:]
if args[:1] == ['--relief']:
    RELIEF = args[1]
    args = args[2:]
OUT = args[0]

_im = Image.open(RELIEF).convert('RGB')
_W, _H = _im.size
_px = _im.load()
HALF = (_W - 1) * 5 / 2.0


def terrain(x, y):
    fx = (x + HALF) / 5.0
    fy = _H - 1 - (y + HALF) / 5.0
    i, j = int(math.floor(fx)), int(math.floor(fy))
    u, v = fx - i, fy - j

    def g(a, b):
        r, gg, bb = _px[min(max(a, 0), _W - 1), min(max(b, 0), _H - 1)]
        return (r + gg + bb) / 3.0

    p = (g(i, j) * (1 - u) * (1 - v) + g(i + 1, j) * u * (1 - v)
         + g(i, j + 1) * (1 - u) * v + g(i + 1, j + 1) * u * v)
    return (255 - p) / 4.0


def fmt(v):
    return ('%.2f' % v).rstrip('0').rstrip('.')


PROG = {'A': 'cb_a_base.txt', 'B': 'cb_b_base.txt', 'C': 'cb_c_base.txt', 'R': 'cb_r_base.txt', 'W': 'cb_w_base.txt'}


def team_objects(team, side, start, ids):
    """Objects of one team. Team 1 is south (y < 0, faces +y = 270 deg), team 2 north (mirror)."""
    s = -1 if team == 1 else 1          # y sign of this team's half
    ang = 270 if team == 1 else 90      # facing the river (stock dir=1.5 / 0.5 in units of pi)
    out = []

    def obj(kind, x, y, extra='', a=ang, cmd='CreateObject'):
        yy = s * y
        out.append('%s type=%s id=%d pos=%s;%s;%s angle=0;%d;0 %s' % (
            cmd, kind, next(ids), fmt(x), fmt(terrain(x, yy)), fmt(yy), a, extra))

    # grabber with its own PowerCell (CreatePower goes right before its carrier)
    out.append('CreatePower type=PowerCell id=%d pos=0;0;0 angle=0;0;0 energy=1' % next(ids))
    obj('WheeledGrabber', 0, 40, 'team=%d energy=1 script1="%s" scriptReadOnly1=1 scriptRunnable1=1 run=1'
        % (team, PROG[side]))
    obj('Titanium', 0, 38.5, '', a=0)
    obj('Derrick', 0, 57.5, 'magnifyDamage=0 selectable=0')        # neutral (no team), indestructible
    if start == 'quick':
        obj('Converter', -12, 36, 'team=%d' % team)
        obj('BotFactory', -17, 55, 'team=%d' % team)
        obj('PowerStation', 17, 52, 'team=%d energy=1' % team)
        obj('Titanium', 5, 46, '', a=0)
        obj('Titanium', 8, 46, '', a=0)
        obj('PowerCell', 11, 46, 'energy=1', a=0)
    return out


def make(start, sides):
    ids1 = iter(range(1000, 1999))
    ids2 = iter(range(2000, 2999))
    if sides in ('A1', 'B1'):
        s1, s2 = ('A', 'B') if sides == 'A1' else ('B', 'A')
    else:
        s1, s2 = sides[0], sides[1]
    lines = [
        'Title text="Code battle %s %s team1 %s team2 %s"' % (start, sides, s1, s2),
        'Version maj=0 min=1',
        'Mission base="battles" chap=1 rank=4 gametime=0',
        'Map zoom=2',
        'DoneResearch bits=0',
    ]
    lines += team_objects(1, s1, start, ids1)
    lines += team_objects(2, s2, start, ids2)
    d = os.path.join(OUT, '%s-%s' % (start, sides))
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, 'data.sav'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    return d


for start in ('stock', 'quick'):
    for sides in ('A1', 'B1', 'CA', 'AC', 'CB', 'BC', 'RA', 'AR', 'RB', 'BR', 'RC', 'CR',
                  'WA', 'AW', 'WB', 'BW', 'WC', 'CW', 'RW', 'WR'):
        print(make(start, sides))
# sanity: ground heights used
for x, y in ((0, -40), (0, 40), (0, -57.5), (0, 57.5), (-17, -55), (17, 52)):
    print('terrain(%s,%s) = %.2f' % (x, y, terrain(x, y)))
