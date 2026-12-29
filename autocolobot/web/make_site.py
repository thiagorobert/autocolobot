#!/usr/bin/env python3
"""Assemble a deploy-ready site directory (called by build.sh site / play).

Copies the engine (colobot.js/.wasm) and a data pack (colobot.data + its loader colobot-data.js) under
content-hashed names (colobot.<hash>.wasm, ...), and the battle variants as variants/<name>.<hash>.json,
then writes index.html with the build manifest (window.ACWEB_BUILD: mode, commit, hashed names, raw sizes,
variants). Hashed files never change, so they can be cached for a year; only index.html is revalidated.

  make_site.py --mode battle|play|duel --engine DIR --pack DIR --page index.html --out DIR --commit SHA
               [--dirty] [--node NODE]
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import zlib

PLACEHOLDER = 'window.ACWEB_BUILD = null; /* ACWEB_BUILD: build.sh writes the build manifest here */'
SOUND_JS = '<script src="acsound.js"></script>'
CAM_JS = '<script src="accam.js"></script>'
TRAILER_JS = '<script src="actrailer.js"></script>'
REPO = 'https://github.com/thiagorobert/autocolobot'


def digest(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()[:12]


def hashed_copy(src, out_dir, rel_dir=''):
    """Copy src to out_dir/rel_dir/<stem>.<hash><ext>; return the relative name."""
    base = os.path.basename(src)
    stem, ext = base.split('.', 1)
    name = '%s.%s.%s' % (stem, digest(src), ext)
    rel = os.path.join(rel_dir, name) if rel_dir else name
    os.makedirs(os.path.join(out_dir, rel_dir), exist_ok=True)
    shutil.copyfile(src, os.path.join(out_dir, rel))
    return rel


def brotli_sizes(node, paths):
    """Brotli (quality 11) sizes via Node's zlib (Python has no brotli module here); None without Node."""
    if not node:
        return None
    js = ('const z=require("zlib"),fs=require("fs");for(const p of process.argv.slice(1)){const b=fs.readFileSync(p);'
          'console.log(z.brotliCompressSync(b,{params:{[z.constants.BROTLI_PARAM_QUALITY]:11,'
          '[z.constants.BROTLI_PARAM_SIZE_HINT]:b.length}}).length)}')
    try:
        out = subprocess.run([node, '-e', js] + paths, check=True, capture_output=True, text=True).stdout.split()
        return [int(x) for x in out]
    except (OSError, subprocess.CalledProcessError):
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mode', choices=['battle', 'play', 'duel'], required=True)
    ap.add_argument('--engine', required=True)
    ap.add_argument('--pack', required=True)
    ap.add_argument('--page', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--commit', required=True)
    ap.add_argument('--dirty', action='store_true')
    ap.add_argument('--node', default='')
    ap.add_argument('--sound', default='', help='the sound pack dir (build.sh sound): sounds.bin, sounds.json, music-*.ogg')
    ap.add_argument('--sound-js', default='', help='acsound.js (the mixer)')
    ap.add_argument('--auto', default='', help='auto/levels (play mode): the ready-made programs of the "Auto" button, one <level>.txt each')
    ap.add_argument('--cam-js', default='', help='accam.js (the duel\'s free camera; duel mode only)')
    ap.add_argument('--rules', default='', help='duel mode: codebattle/rules/default, the rules the pack\'s games were installed under (the page gives the engine the same)')
    ap.add_argument('--trailer', default='', help='the trailer dir (build.sh trailer): trailer.json and its files; battle and duel')
    ap.add_argument('--trailer-js', default='', help='actrailer.js (written into the page)')
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    files, sizes = {}, {}
    for name, src_dir in (('colobot.js', a.engine), ('colobot.wasm', a.engine),
                          ('colobot.data', a.pack), ('colobot-data.js', a.pack)):
        src = os.path.join(src_dir, name)
        files[name] = hashed_copy(src, a.out)
        sizes[name] = os.path.getsize(src)

    variants = None
    vdir = os.path.join(a.pack, 'variants')
    if a.mode in ('battle', 'duel') and os.path.isfile(os.path.join(vdir, 'index.json')):
        index = json.load(open(os.path.join(vdir, 'index.json')))
        vfiles = {}
        for v in index['variants']:
            if v != index['default']:
                vfiles[v] = hashed_copy(os.path.join(vdir, v + '.json'), a.out, 'variants')
        for v in index.get('bases', []):        # files several variants share (a variant's "base"): not in the picker
            vfiles[v] = hashed_copy(os.path.join(vdir, v + '.json'), a.out, 'variants')
        variants = {'default': index['default'], 'variants': index['variants'], 'files': vfiles}
        if index.get('labels'): variants['labels'] = index['labels']   # (round 11) the evolved games' names for the picker
        if index.get('env'): variants['env'] = index['env']            # (int19) a game's trial rules for the engine
        if index.get('featured'): variants['featured'] = index['featured']   # (int19) the game of an address that names none
        if index.get('seeds'): variants['seeds'] = index['seeds']   # (int20) an evolved game's own seed: the one its caption is about

    # The community levels (make_levels.py; play only): one pack each, fetched when the player asks for it, so none
    # is in the first-visit size below.
    levels = None
    ldir = os.path.join(a.pack, 'levels')
    if a.mode == 'play' and os.path.isfile(os.path.join(ldir, 'index.json')):
        levels = json.load(open(os.path.join(ldir, 'index.json')))['packs']
        for e in levels:
            e['file'] = hashed_copy(os.path.join(ldir, e['file']), a.out, 'levels')

    # Sound: the mixer script, the pack (one file of Ogg Vorbis sounds, its index in the manifest) and the music.
    # The page fetches the pack once the level runs and the music when the sound is switched on, so neither is
    # in the first-visit size below.
    sound, sound_js = None, None
    if a.sound and a.sound_js and os.path.isfile(os.path.join(a.sound, 'sounds.json')):
        idx = json.load(open(os.path.join(a.sound, 'sounds.json')))
        sound_js = hashed_copy(a.sound_js, a.out)
        sound = {'pack': hashed_copy(os.path.join(a.sound, 'sounds.bin'), a.out), 'sounds': idx['sounds'],
                 'music': {n: hashed_copy(os.path.join(a.sound, f), a.out) for n, f in idx.get('music', {}).items()}}
        sound['bytes'] = {'pack': os.path.getsize(os.path.join(a.sound, 'sounds.bin')),
                          'music': sum(os.path.getsize(os.path.join(a.out, f)) for f in sound['music'].values()),
                          'js': os.path.getsize(a.sound_js)}

    # "Auto" (play only): the levels' ready-made programs in one small file, fetched when the button is first pressed
    # (not in the first download). The manifest lists the levels that have one: the button shows only there.
    auto = None
    if a.mode == 'play' and a.auto and os.path.isdir(a.auto):
        specs = {f[:-4]: open(os.path.join(a.auto, f), encoding='utf-8').read() for f in sorted(os.listdir(a.auto)) if f.endswith('.txt')}
        if specs:
            tmp = os.path.join(a.out, 'auto.json')
            with open(tmp, 'w', encoding='utf-8') as f:
                json.dump(specs, f, sort_keys=True, separators=(',', ':'))
            auto = {'file': hashed_copy(tmp, a.out, 'auto'), 'levels': sorted(specs), 'bytes': os.path.getsize(tmp)}
            os.remove(tmp)

    # (int17) The duel's rules: the engine's environment for every game of this pack (COLOBOT_RULES, COLOBOT_FLY_*).
    rules = None
    if a.mode == 'duel' and a.rules and os.path.isfile(a.rules):
        rules = dict(l.split('#')[0].strip().split('=', 1) for l in open(a.rules) if '=' in l.split('#')[0])
        if not rules.get('COLOBOT_RULES'): rules = None

    # (int21) The trailer (battle and duel; the live page takes the duel's): two videos, the poster and the card's small
    # picture under hashed names. None of it is in the first download: the videos and the poster are fetched on a click,
    # the card's picture when the card shows (a first visit to the battle page). The script goes into the page itself.
    trailer = None
    if a.mode != 'play' and a.trailer and a.trailer_js and os.path.isfile(os.path.join(a.trailer, 'trailer.json')):
        t = json.load(open(os.path.join(a.trailer, 'trailer.json')))
        trailer = {'seconds': t['seconds'], 'bytes': {}}
        for k in ('v1080', 'v720', 'poster', 'card'):
            trailer[k] = hashed_copy(os.path.join(a.trailer, t[k]), a.out)
            trailer['bytes'][k] = os.path.getsize(os.path.join(a.trailer, t[k]))

    wire = brotli_sizes(a.node, [os.path.join(a.out, files[n]) for n in ('colobot.js', 'colobot.wasm', 'colobot.data', 'colobot-data.js')])
    manifest = {
        'mode': a.mode,
        'commit': a.commit,
        'dirty': a.dirty,
        'repo': REPO,
        'files': files,
        'sizes': sizes,
        'variants': variants,
        'rules': rules,
        'sound': sound,
        'levels': levels,
        'auto': auto,
        'trailer': trailer,
        'wireMB': round(sum(wire) / 1e6, 1) if wire else None,
    }
    page = open(a.page, encoding='utf-8').read()
    if page.count(PLACEHOLDER) != 1:
        sys.exit('make_site.py: the ACWEB_BUILD placeholder is missing from ' + a.page)
    if page.count(SOUND_JS) != 1:
        sys.exit('make_site.py: the acsound.js script tag is missing from ' + a.page)
    page = page.replace(SOUND_JS, '<script src="%s"></script>' % sound_js if sound_js else '')
    # The free camera: the duel page only.
    if page.count(CAM_JS) != 1:
        sys.exit('make_site.py: the accam.js script tag is missing from ' + a.page)
    cam_js = hashed_copy(a.cam_js, a.out) if a.mode == 'duel' and a.cam_js else None
    page = page.replace(CAM_JS, '<script src="%s"></script>' % cam_js if cam_js else '')
    if page.count(TRAILER_JS) != 1:
        sys.exit('make_site.py: the actrailer.js script tag is missing from ' + a.page)
    page = page.replace(TRAILER_JS, '<script>\n%s</script>' % open(a.trailer_js, encoding='utf-8').read() if trailer else '')
    page = page.replace(PLACEHOLDER, 'window.ACWEB_BUILD = ' + json.dumps(manifest, sort_keys=True) + ';')
    with open(os.path.join(a.out, 'index.html'), 'w', encoding='utf-8') as f:
        f.write(page)
    with open(os.path.join(a.out, 'site.json'), 'w') as f:
        json.dump(manifest, f, indent=1, sort_keys=True)

    print('   %s site %s (commit %s%s)' % (a.mode, a.out, a.commit[:12], ', DIRTY TREE' if a.dirty else ''))
    print('   %-34s %10s %10s %10s' % ('file', 'raw', 'gzip -9', 'brotli 11'))
    names = sorted(files.values()) + sorted(variants['files'].values() if variants else [])
    brs = brotli_sizes(a.node, [os.path.join(a.out, n) for n in names]) or [0] * len(names)
    for n, br in zip(names, brs):
        raw = open(os.path.join(a.out, n), 'rb').read()
        print('   %-34s %10d %10d %10d' % (n, len(raw), len(zlib.compress(raw, 9)), br))
    if sound:
        b = sound['bytes']
        print('   sound (not compressible; fetched after the level starts / when switched on): pack %d, music %d, %s %d (raw)' % (
            b['pack'], b['music'], sound_js, b['js']))
    if trailer:
        b = trailer['bytes']
        print('   trailer (fetched on a click; the card\'s picture with the card): 1080p %d, 720p %d, poster %d, card %d, script in the page %d (raw)' % (
            b['v1080'], b['v720'], b['poster'], b['card'], os.path.getsize(a.trailer_js)))
    if wire:
        print('   on the wire (brotli, first visit, without variants and the page): %.1f MB' % (sum(wire) / 1e6))


if __name__ == '__main__':
    main()
