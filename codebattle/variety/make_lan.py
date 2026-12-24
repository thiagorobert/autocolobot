#!/usr/bin/env python3
"""Round 31: put the variety sample games on a copy of a built duel page, as ?variant=<game> entries.

  make_lan.py <built duel page dir (e.g. the LAN copy of int15's)> <out dir> [game ...]      # default: every game in games.json

Each game is a variant file with the installed programs and save (install_variety.py) plus the models the built
page's data pack lacks: the big tracked body, the Thumper's hammer, the Phazer's cannon (the duel pack carries only
what the stock teams build; data-manifest-duel.txt). The page's engine, level and data pack are untouched.
"""
import glob, hashlib, json, os, re, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE))
MODELS = ['roller1.mod', 'roller2.mod', 'roller3.mod', 'roller2t.mod', 'roller3t.mod', 'roller2c.mod', 'roller3p.mod']
GAMES = json.load(open(os.path.join(HERE, 'games.json')))

def main():
    src, out = sys.argv[1:3]
    names = sys.argv[3:] or list(GAMES)
    if not os.path.exists(os.path.join(out, 'index.html')): shutil.copytree(src, out, dirs_exist_ok=True)
    s = open(os.path.join(out, 'index.html'), encoding='utf-8').read()
    m = re.search(r'window\.ACWEB_BUILD = (\{.*?\});?</script>', s, re.S)
    b = json.loads(m.group(1)); v = b['variants']
    for name in names:
        save = os.path.join(tempfile.mkdtemp(), 'codebattle', 'save'); os.makedirs(save)
        subprocess.run([os.path.join(HERE, 'install_variety.py'), name], env=dict(os.environ, CB_SAVEDIR=save), check=True, stdout=subprocess.DEVNULL)
        files = {}
        for f in sorted(os.listdir(save + '/ai')): files['ai/' + f] = open(f'{save}/ai/{f}', encoding='latin-1').read()
        files['savegame/thiago/saveTropica3/data.sav'] = open(save + '/savegame/thiago/saveTropica3/data.sav', encoding='latin-1').read()
        for mod in MODELS:
            files['models/' + mod] = open(os.path.join(ROOT, 'autocolobot/colobot/data/models', mod), 'rb').read().decode('latin-1')
        vname = 'variety-' + name
        doc = json.dumps({'variant': vname, 'files': files})
        h = hashlib.sha1(doc.encode('latin-1', 'replace')).hexdigest()[:12]
        for old in glob.glob(f'{out}/variants/{vname}.*.json'): os.remove(old)
        open(f'{out}/variants/{vname}.{h}.json', 'w', encoding='utf-8').write(doc)
        v['files'][vname] = f'variants/{vname}.{h}.json'; v['labels'][vname] = GAMES[name]['label']
        if vname not in v['variants']: v['variants'].append(vname)
        shutil.rmtree(os.path.dirname(os.path.dirname(save)))
        print(vname, len(files), 'files', len(doc) // 1024, 'KB', 'seed', GAMES[name]['seed'])
    s = s[:m.start(1)] + json.dumps(b) + s[m.end(1):]
    open(os.path.join(out, 'index.html'), 'w', encoding='utf-8').write(s)

if __name__ == '__main__':
    main()
