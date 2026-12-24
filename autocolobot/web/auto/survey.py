#!/usr/bin/env python3
"""A table of the stock levels for the "Auto" estimate: what the player has in each (units, buildings to build,
research), what a program must respect (tokens it must or must not use) and what ends the level.
   survey.py <data/levels> [--tsv]"""
import os, re, sys
root = sys.argv[1]
rows = []
for cat in ('missions', 'freemissions', 'exercises', 'challenges', 'battles'):
    cdir = os.path.join(root, cat)
    for chap in sorted(d for d in os.listdir(cdir) if d.startswith('chapter')):
        for lvl in sorted(d for d in os.listdir(os.path.join(cdir, chap)) if d.startswith('level')):
            f = os.path.join(cdir, chap, lvl, 'scene.txt')
            if not os.path.isfile(f): continue
            text = open(f, encoding='utf-8', errors='replace').read()
            lines = [l for l in text.split('\n') if l.strip() and not l.lstrip().startswith('//')]
            name = '%s%d%02d' % (cat, int(chap[7:]), int(lvl[5:]))
            title = next((re.search(r'text="([^"]*)"', l).group(1) for l in lines if l.startswith('Title.E')), '?')
            units, soluce, enemies = {}, [], 0
            for l in lines:
                if not l.startswith('CreateObject'): continue
                t = re.search(r'type=(\w+)', l).group(1)
                sel = re.search(r'selectable=(\d)', l)
                bot = re.match(r'(Wheeled|Tracked|Winged|Legged|Heavy)\w+|Me$|Subber|Shielder|Thumper|PhazerShooter|Recycler|Scribbler|PracticeBot|Target\w*Bot', t)
                if t.startswith('Alien'): enemies += 1
                if bot and (sel is None or sel.group(1) == '1'):
                    units[t] = units.get(t, 0) + 1
                    s = re.search(r'soluce="([^"]*)"', l)
                    if s: soluce.append(s.group(1))
            build = [re.search(r'type=(\w+)', l).group(1) for l in lines if l.startswith('EnableBuild')]
            research = [re.search(r'type=(\w+)', l).group(1) for l in lines if l.startswith('EnableResearch')]
            ends = [l for l in lines if l.startswith('EndMissionTake')]
            endk = []
            for l in ends:
                t = re.search(r'type=(\w+)', l); lost = re.search(r'lost=(\d+)', l)
                if lost and not re.search(r'm(in|ax)=', l): continue
                endk.append((t.group(1) if t else 'Any') + (re.search(r' (min=\d+|max=\d+)', l) or re.search('()', l)).group(1))
            must = [re.search(r'text="([^"]*)"', l).group(1) for l in lines if l.startswith('ObligatoryToken')]
            mustnot = [re.search(r'text="([^"]*)"', l).group(1) for l in lines if l.startswith('ProhibitedToken')]
            rows.append(dict(name=name, title=title, units=units, build=build, research=research, ends=endk, must=must, mustnot=mustnot,
                             soluce=soluce, enemies=enemies, base='SpaceShip' in text, ctl='LevelController' in text,
                             noend=not ends and 'LevelController' not in text))
for r in rows:
    u = ' '.join('%s%s' % (k, 'x%d' % v if v > 1 else '') for k, v in r['units'].items())
    print('\t'.join([r['name'], r['title'][:28], u, 'build:%d' % len(r['build']), 'res:%d' % len(r['research']), 'aliens:%d' % r['enemies'],
                     'ship' if r['base'] else '-', 'must:' + ','.join(r['must']), 'not:' + ','.join(r['mustnot']),
                     'soluce:' + ','.join(r['soluce']), 'end:' + ' '.join(r['ends'])[:60] + (' NOEND' if r['noend'] else '') + (' ctl' if r['ctl'] else '')]))
