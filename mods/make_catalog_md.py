#!/usr/bin/env python3
"""mods/catalog.md from mods/catalog.json (run after editing the JSON): python3 mods/make_catalog_md.py"""
import json, os
d = os.path.dirname(os.path.abspath(__file__))
c = json.load(open(os.path.join(d, 'catalog.json'), encoding='utf-8'))
cell = lambda s: str(s or '').replace('|', '/').replace('\n', ' ')
b = [e for e in c['levels'] if e.get('bundle')]
n = [e for e in c['levels'] if not e.get('bundle')]
o = ['# Community levels and mods for Colobot Gold: the catalog', '',
     'Generated from `catalog.json` by `make_catalog_md.py`; edit the JSON. %d sets found, %d on the game page.' % (len(c['levels']), len(b)), '',
     'A set goes on the game page only if its licence allows passing it on (GPL, CC BY, CC BY-SA, CC0, MIT, or the',
     "author's own words). The others are listed for the record and were not uploaded anywhere.", '',
     '## On the game page (`"bundle": true`)', '', '| set | author | licence | source | format | checked |', '|---|---|---|---|---|---|']
for e in b:
    o.append('| **%s** (`%s`): %s | %s | %s | %s (%s) | %s | %s |' % tuple(cell(x) for x in (
        e['title'], e['id'], e.get('about'), e.get('author'), e.get('licence'), e.get('source'), e.get('fetched'), e.get('format'), e.get('checked'))))
o += ['', '## Found, not on the game page', '', '| set | author | licence | format, size | does it load here | where |', '|---|---|---|---|---|---|']
for e in n:
    where = cell(e.get('source')) + (' ; download: ' + cell(e['download']) if e.get('download') else '') + (' ; sha256 ' + e['sha256'] + ', fetched ' + cell(e.get('fetched')) if e.get('sha256') else '')
    o.append('| **%s** (`%s`): %s | %s | %s | %s; %s | %s | %s |' % tuple(cell(x) for x in (
        e['title'], e['id'], e.get('about'), e.get('author'), e.get('licence'), e.get('format'), e.get('size'), e.get('loads'), where)))
s = c['searched']
o += ['', '## Where it was searched (%s)' % s['date'], ''] + ['- ' + w for w in s['where']] + ['', s.get('local_test', ''), '']
open(os.path.join(d, 'catalog.md'), 'w', encoding='utf-8').write('\n'.join(o))
print(len(b), 'bundled,', len(n), 'not')
