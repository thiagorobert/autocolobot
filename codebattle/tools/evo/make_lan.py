#!/usr/bin/env python3
"""Round 32: put evolved games on a copy of a built duel page, as ?variant=<name> entries (after variety/make_lan.py).

  make_lan.py <built duel page dir> <out dir> <game.json> [<game.json> ...]

A game.json is what `evo.py export` writes (name, label, start, seed, a, b). Each game becomes one variant file with the
installed programs and save (evo.assemble), the long map's level for a long-* start, and, for a team with a Phazer,
the models the page's data pack lacks. The page's engine, level and data pack are untouched.
Needs BUILD_DIR and NODE as evo.py does (only for the template install).
"""
import glob, hashlib, json, os, re, shutil, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); CB = os.path.dirname(os.path.dirname(HERE)); ROOT = os.path.dirname(CB)
sys.path.insert(0, HERE)
import evo
MODELS = ['roller1.mod', 'roller2.mod', 'roller3.mod', 'roller2t.mod', 'roller3t.mod', 'roller2c.mod', 'roller3p.mod']

def main():
    src, out = sys.argv[1:3]
    if not os.path.exists(os.path.join(out, 'index.html')): shutil.copytree(src, out, dirs_exist_ok=True)
    s = open(os.path.join(out, 'index.html'), encoding='utf-8').read()
    m = re.search(r'window\.ACWEB_BUILD = (\{.*?\});?</script>', s, re.S)
    b = json.loads(m.group(1)); v = b['variants']
    tmp = tempfile.mkdtemp()
    for gf in sys.argv[3:]:
        g = json.load(open(gf)); name = g['name']
        evo.set_rules(g.get('rules') or [], g.get('fly'), g.get('phz'), g.get('lab'))           # the game's trial rules: its programs and the page's engine variables
        save = os.path.join(tmp, name, 'codebattle', 'save'); os.makedirs(os.path.dirname(save))
        evo.assemble(os.path.join(tmp, 'state'), save, g['start'], g['a'], g['b'])
        files = {}
        for f in sorted(os.listdir(save + '/ai')): files['ai/' + f] = open(f'{save}/ai/{f}', encoding='latin-1').read()
        files['savegame/thiago/saveTropica3/data.sav'] = open(save + '/savegame/thiago/saveTropica3/data.sav', encoding='latin-1').read()
        if g['start'].startswith('long-') or 'mirrormap' in evo.RULES:   # (round 50) rule mirrormap: the short map's level folder holds the mirrored relief
            lv = 'levels/battles/chapter001/level005' if g['start'].startswith('long-') else 'levels/battles/chapter001/level004'
            for d, _, fs in os.walk(os.path.join(save, lv)):
                for f in sorted(fs):
                    p = os.path.join(d, f); files[os.path.relpath(p, save)] = open(p, 'rb').read().decode('latin-1')
        if evo.has_mortar(g['a']) or evo.has_mortar(g['b']):
            for mod in MODELS:
                files['models/' + mod] = open(os.path.join(ROOT, 'autocolobot/colobot/data/models', mod), 'rb').read().decode('latin-1')
        doc = json.dumps({'variant': name, 'files': files})
        h = hashlib.sha1(doc.encode('latin-1', 'replace')).hexdigest()[:12]
        for old in glob.glob(f'{out}/variants/{name}.*.json'): os.remove(old)
        open(f'{out}/variants/{name}.{h}.json', 'w', encoding='utf-8').write(doc)
        v['files'][name] = f'variants/{name}.{h}.json'; v['labels'][name] = g.get('label') or name
        if name not in v['variants']: v['variants'].append(name)
        env = evo.rules_env({})
        if env: v.setdefault('env', {})[name] = env
        elif name in v.get('env', {}): del v['env'][name]
        print(name, len(files), 'files', len(doc) // 1024, 'KB', 'seed', g['seed'], g['start'])
    shutil.rmtree(tmp, ignore_errors=True)
    s = s[:m.start(1)] + json.dumps(b) + s[m.end(1):]
    open(os.path.join(out, 'index.html'), 'w', encoding='utf-8').write(s)

if __name__ == '__main__':
    main()
