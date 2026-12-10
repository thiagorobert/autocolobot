#!/usr/bin/env python3
"""Generate the V6 rebalance variants from variants/v6-all-flyers (2026-12-08).

    python3 make_v6_variants.py            # (re)writes the variant dirs listed in CONFIGS

Each variant dir gets a `parent` file (run_volcano.sh applies the parents' overlays first) and a
savegame/data.sav derived from v6-all-flyers' save:
  - `keep`:   WingedShooter ids to keep (others are removed with their NuclearCell)
  - `tanks`:  WingedShooter ids turned into TrackedShooters running volcano_tank.txt
  - `qshield`: queen toughness (v6 / V5: 0.5; damage is 0.001 per particle hit -> 500 hits per queen).
              Shield is capped at 1.0 by the engine, so values above 1 become shield=1 plus
              magnifyDamage=1/qshield (q2 = 2000 hits per queen).
Mixed squads also get scene/scene.txt with the lose condition "no shooter left" (tool=Shooter
counts WingedShooter + TrackedShooter) instead of "no WingedShooter left", and (2026-12-09 eve) the live
autocam intro line "AutocamIntro live=1" (their tanks and flyers hold on introactive()).
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, 'v6-all-flyers')
ALL_WS = [150, 151, 152, 153, 154, 155, 300]

# name: (parents, keep, tanks, qshield)
CONFIGS = {
    'v6-3f':         (['v6-all-flyers'], [150, 151, 152], [], 0.5),
    'v6-4f':         (['v6-all-flyers'], [150, 151, 152, 153], [], 0.5),
    'v6-3f-q1':      (['v6-all-flyers'], [150, 151, 152], [], 1.0),
    'v6-4f-q1':      (['v6-all-flyers'], [150, 151, 152, 153], [], 1.0),
    'v6-2f-q1':      (['v6-all-flyers'], [150, 151], [], 1.0),
    'v6-2f-q2':      (['v6-all-flyers'], [150, 151], [], 2.0),
    'v6-3f-q2':      (['v6-all-flyers'], [150, 151, 152], [], 2.0),
    'v6-3f-q3':      (['v6-all-flyers'], [150, 151, 152], [], 3.0),
    # mixed: 3 flyers + 3 aimed tanks (v5-aim2 tank script: full-range friendly-fire check;
    # parents applied in order)
    'v6-mix':        (['v6-all-flyers', 'v5-aim2'], [150, 151, 152, 153, 154, 155], [153, 154, 155], 0.5),
    'v6-mix-q1':     (['v6-all-flyers', 'v5-aim2'], [150, 151, 152, 153, 154, 155], [153, 154, 155], 1.0),
    'v6-mix-q2':     (['v6-all-flyers', 'v5-aim2'], [150, 151, 152, 153, 154, 155], [153, 154, 155], 2.0),
}


def bot_id(line):
    m = re.search(r'\bid=(\d+)\b', line)
    return int(m.group(1)) if m else None


def make_save(keep, tanks, qshield):
    lines = open(os.path.join(SRC, 'savegame', 'data.sav'), encoding='latin-1').read().split('\n')
    out = []
    i = 0
    while i < len(lines):
        ln = lines[i]
        # a NuclearCell line directly followed by its bot
        if ln.startswith('CreatePower') and i + 1 < len(lines) and 'type=WingedShooter' in lines[i + 1]:
            bot = lines[i + 1]
            bid = bot_id(bot)
            if bid in keep:
                if bid in tanks:
                    bot = bot.replace('type=WingedShooter', 'type=TrackedShooter') \
                             .replace('script1="flyer.txt"', 'script1="volcano_tank.txt"')
                out += [ln, bot]
            i += 2
            continue
        if 'type=AlienQueen' in ln:
            # SetShield() clamps to 1.0 (old_object.cpp), so a "shield" above 1 is made with
            # magnifyDamage = 1/qshield (damage taken = force x magnifyDamage; old_object.cpp:1111)
            ln = re.sub(r'\bshield=[\d.]+', 'shield=%g' % min(qshield, 1.0), ln)
            assert 'magnifyDamage' not in ln
            if qshield > 1.0:
                ln = ln.replace(' type=AlienQueen', ' magnifyDamage=%.4g type=AlienQueen' % (1.0 / qshield))
        out.append(ln)
        i += 1
    s = '\n'.join(out)
    for bid in ALL_WS:
        assert (('id=%d ' % bid) in s) == (bid in keep), bid
    return s


FLY_H = 'MaxFlyingHeight max=150\n'
LIVE_INTRO = ('// Autocolobot (2026-12-09 eve): the autocam intro flyover does not freeze the world; the tanks and the\n'
              '// flyers hold on the CBOT signal introactive() until it ends, the ants wander meanwhile (engine; stock: no\n'
              '// such line)\n'
              'AutocamIntro live=1\n')


def main():
    scene = open(os.path.join(SRC, 'scene', 'scene.txt'), encoding='latin-1').read()
    lose_ws = 'EndMissionTake pos=0.00;0.00 dist=25000.00 type=WingedShooter lost=0'
    assert lose_ws in scene
    for name, (parents, keep, tanks, qshield) in CONFIGS.items():
        d = os.path.join(HERE, name)
        os.makedirs(os.path.join(d, 'savegame'), exist_ok=True)
        with open(os.path.join(d, 'parent'), 'w') as f:
            f.write('\n'.join(parents) + '\n')
        with open(os.path.join(d, 'savegame', 'data.sav'), 'w', encoding='latin-1') as f:
            f.write(make_save(keep, tanks, qshield))
        if tanks:
            os.makedirs(os.path.join(d, 'scene'), exist_ok=True)
            mixed = scene.replace(lose_ws, '// Autocolobot mixed squad: lose when no shooter (WS or TS) is left\n'
                                  'EndMissionTake pos=0.00;0.00 dist=25000.00 tool=Shooter lost=0')
            # live autocam intro (2026-12-09 eve, brief-05 s3): the v5-aim2 tanks and the v6 flyers hold on
            # introactive() (CBOT) until the intro flyover ends; the ants wander meanwhile
            assert mixed.count(FLY_H) == 1
            mixed = mixed.replace(FLY_H, FLY_H + LIVE_INTRO)
            with open(os.path.join(d, 'scene', 'scene.txt'), 'w', encoding='latin-1') as f:
                f.write(mixed)
        print(name, 'flyers', [b for b in keep if b not in tanks], 'tanks', tanks, 'qshield', qshield)


if __name__ == '__main__':
    main()
