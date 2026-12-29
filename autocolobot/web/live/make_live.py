#!/usr/bin/env python3
"""Assemble the live page's site (called by build.sh live).

  make_live.py --duel DIR --page live.html --schedule schedule.json --schedule-js live-schedule.js --out DIR
               --commit SHA [--dirty] [--share IMAGE] [--base-url URL] [--trees codebattle=SHA,engine=SHA] [--force-stale]
               [--variants DIR]
  make_live.py --missing --duel DIR --schedule schedule.json     # the table's games the duel site has no file for

The site is the duel site (build.sh duel: the engine, the pack, the variants, the sound, under their hashed names)
with its page as stage.html, plus the live page as index.html: the build manifest (window.ACLIVE: commit, the match
table, the share image's name) written into it, live-schedule.js under a hashed name. --share: the image for link
previews (og:image; live/make_share.py), copied under a hashed name; --base-url makes its address absolute, as link
previews want it (none yet: the page has no address of its own).
The table goes into the page packed (live-schedule.js reads both forms): every team and game once, a match of the day's
order as one number, the referee's line as its 32-bit hash. That is what keeps a day of matches at a few kB.
--variants: the files of the table's games the duel site does not offer (the hand-written pairings the other way
round; build.sh live makes them as it makes the duel's own), added to the stage's list here, so the duel page's
picker stays as it is.
The table must have been played on this checkout's programs and engine (--trees against the table's own): a stale
table would promise results the build does not play.
"""
import argparse
import gzip
import hashlib
import json
import os
import re
import shutil
import sys

PLACEHOLDER = 'window.ACLIVE = null; /* ACLIVE: make_live.py writes the build manifest here */'
SCHED_JS = '<script src="live-schedule.js"></script>'
TRAILER_JS = '<script src="actrailer.js"></script>'
SHARE = '<!-- ACLIVE_SHARE: make_live.py puts the share image\'s tags here -->'
REPO = 'https://github.com/thiagorobert/autocolobot'


def hashed_copy(src, out_dir):
    stem, ext = os.path.basename(src).split('.', 1)
    name = '%s.%s.%s' % (stem, hashlib.sha256(open(src, 'rb').read()).hexdigest()[:12], ext)
    shutil.copyfile(src, os.path.join(out_dir, name))
    return name


def line_hash(text):
    """live-schedule.js's hash(): FNV-1a, 32 bits, eight hex digits."""
    h = 0x811c9dc5
    for c in text.encode('latin-1'):
        h = ((h ^ c) * 0x01000193) & 0xffffffff
    return '%08x' % h


def pack(table):
    """The page's form of the table (live-schedule.js, gamesOf)."""
    teams, variants, games = [], [], []
    ti, vi = {}, {}

    def team(t):
        if t['name'] not in ti:
            ti[t['name']] = len(teams)
            teams.append([t['name'], t['style'], int(bool(t['evolved']))])
        return ti[t['name']]
    for g in table['games']:
        if g['variant'] not in vi:
            vi[g['variant']] = len(variants)
            variants.append([g['variant'], team(g['blue']), team(g['red']), g['map']])
        end = g['end']
        games.append([vi[g['variant']], g['seed'], int(end) if end == int(end) else end, g['winner'], g['reason'], line_hash(g['line']), int(bool(g['feature']))])
    out = {k: v for k, v in table.items() if k not in ('games', 'stats')}
    out.update(teams=teams, variants=variants, games=games)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--duel', required=True)
    ap.add_argument('--page')
    ap.add_argument('--missing', action='store_true')
    ap.add_argument('--variants', default='')
    ap.add_argument('--schedule', required=True)
    ap.add_argument('--schedule-js')
    ap.add_argument('--out')
    ap.add_argument('--commit')
    ap.add_argument('--dirty', action='store_true')
    ap.add_argument('--share', default='')
    ap.add_argument('--base-url', default='')
    ap.add_argument('--trees', default='')
    ap.add_argument('--force-stale', action='store_true')
    ap.add_argument('--trailer-js', default='', help='actrailer.js: written into the page when the duel site has the trailer')
    a = ap.parse_args()

    table = json.load(open(a.schedule))
    duel = json.load(open(os.path.join(a.duel, 'site.json')))
    if duel.get('mode') != 'duel':
        sys.exit('make_live.py: %s is not a duel site' % a.duel)
    if table.get('version') != 2:
        sys.exit('make_live.py: %s is not a version 2 table (make_schedule.py table)' % a.schedule)
    have = set(duel['variants']['variants'])
    missing = sorted({g['variant'] for g in table['games']} - have)
    if a.missing:
        print(' '.join(missing))
        return
    lost = [v for v in missing if not (a.variants and os.path.isfile(os.path.join(a.variants, v + '.json')))]
    if lost:
        sys.exit('make_live.py: the table plays games neither the duel site nor --variants has: ' + ', '.join(lost))
    for kv in filter(None, a.trees.split(',')):
        k, v = kv.split('=')
        if table.get('trees', {}).get(k) != v:
            msg = 'make_live.py: the table was played on another %s tree (%s, this checkout: %s): make_schedule.py play + table' % (
                k, table.get('trees', {}).get(k), v)
            if not a.force_stale:
                sys.exit(msg)
            print('   WARNING: ' + msg, file=sys.stderr)

    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    shutil.copytree(a.duel, a.out)
    os.rename(os.path.join(a.out, 'index.html'), os.path.join(a.out, 'stage.html'))
    os.rename(os.path.join(a.out, 'site.json'), os.path.join(a.out, 'stage.json'))
    if missing:
        # the stage's own list (its manifest in stage.html and stage.json): the extra games under hashed names
        stage = open(os.path.join(a.out, 'stage.html'), encoding='utf-8').read()
        m = re.search(r'window\.ACWEB_BUILD = (\{.*\});', stage)
        if not m:
            sys.exit('make_live.py: no build manifest in the duel page')
        man = json.loads(m.group(1))
        for v in missing:
            man['variants']['variants'].append(v)
            man['variants']['files'][v] = 'variants/' + hashed_copy(os.path.join(a.variants, v + '.json'), os.path.join(a.out, 'variants'))
        stage = stage[:m.start(1)] + json.dumps(man, sort_keys=True) + stage[m.end(1):]
        open(os.path.join(a.out, 'stage.html'), 'w', encoding='utf-8').write(stage)
        json.dump(man, open(os.path.join(a.out, 'stage.json'), 'w'), indent=1, sort_keys=True)
    js = hashed_copy(a.schedule_js, a.out)
    share = hashed_copy(a.share, a.out) if a.share and os.path.isfile(a.share) else None

    # (int21) the trailer: the duel site's own files (copied with it above), named in this page's manifest too
    trailer = duel.get('trailer') if a.trailer_js else None
    manifest = {'commit': a.commit, 'dirty': a.dirty, 'repo': REPO, 'stage': 'stage.html', 'schedule': pack(table), 'share': share, 'trailer': trailer}
    page = open(a.page, encoding='utf-8').read()
    for needle in (PLACEHOLDER, SCHED_JS, SHARE, TRAILER_JS):
        if page.count(needle) != 1:
            sys.exit('make_live.py: %r is missing from %s' % (needle[:40], a.page))
    tags = ''
    if share:
        url = (a.base_url.rstrip('/') + '/' if a.base_url else '') + share
        tags = ('<meta property="og:image" content="%s">\n<meta property="og:image:width" content="1200">\n'
                '<meta property="og:image:height" content="630">\n<meta name="twitter:card" content="summary_large_image">' % url)
    page = page.replace(TRAILER_JS, '<script>\n%s</script>' % open(a.trailer_js, encoding='utf-8').read() if trailer else '')
    page = page.replace(SHARE, tags).replace(SCHED_JS, '<script src="%s"></script>' % js)
    page = page.replace(PLACEHOLDER, 'window.ACLIVE = ' + json.dumps(manifest, sort_keys=True, separators=(',', ':')) + ';')
    with open(os.path.join(a.out, 'index.html'), 'w', encoding='utf-8') as f:
        f.write(page)
    with open(os.path.join(a.out, 'site.json'), 'w') as f:
        json.dump({k: v for k, v in manifest.items() if k != 'schedule'} | {'mode': 'live', 'matches': len(table['order']), 'games': len(table['games'])}, f, indent=1, sort_keys=True)
    packed = len(json.dumps(manifest['schedule'], separators=(',', ':')))
    print('   live site %s (commit %s%s): %d matches of %d games in the table (%d bytes of the page\'s %d; gzip %d of %d), %d extra game files, share image %s' % (
        a.out, a.commit[:12], ', DIRTY TREE' if a.dirty else '', len(table['order']), len(table['games']), packed, len(page.encode()),
        len(gzip.compress(json.dumps(manifest['schedule'], separators=(',', ':')).encode())), len(gzip.compress(page.encode())), len(missing), share or 'none'))


if __name__ == '__main__':
    main()
