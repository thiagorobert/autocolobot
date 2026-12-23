#!/usr/bin/env python3
"""Assemble the live page's site (called by build.sh live).

  make_live.py --duel DIR --page live.html --schedule schedule.json --schedule-js live-schedule.js --out DIR
               --commit SHA [--dirty] [--share IMAGE] [--base-url URL] [--trees codebattle=SHA,engine=SHA] [--force-stale]

The site is the duel site (build.sh duel: the engine, the pack, the variants, the sound, under their hashed names)
with its page as stage.html, plus the live page as index.html: the build manifest (window.ACLIVE: commit, the match
table, the share image's name) written into it, live-schedule.js under a hashed name. --share: the image for link
previews (og:image; live/make_share.py), copied under a hashed name; --base-url makes its address absolute, as link
previews want it (none yet: the page has no address of its own).
The table must have been played on this checkout's programs and engine (--trees against the table's own): a stale
table would promise results the build does not play.
"""
import argparse
import hashlib
import json
import os
import shutil
import sys

PLACEHOLDER = 'window.ACLIVE = null; /* ACLIVE: make_live.py writes the build manifest here */'
SCHED_JS = '<script src="live-schedule.js"></script>'
SHARE = '<!-- ACLIVE_SHARE: make_live.py puts the share image\'s tags here -->'
REPO = 'https://github.com/thiagorobert/autocolobot'


def hashed_copy(src, out_dir):
    stem, ext = os.path.basename(src).split('.', 1)
    name = '%s.%s.%s' % (stem, hashlib.sha256(open(src, 'rb').read()).hexdigest()[:12], ext)
    shutil.copyfile(src, os.path.join(out_dir, name))
    return name


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--duel', required=True)
    ap.add_argument('--page', required=True)
    ap.add_argument('--schedule', required=True)
    ap.add_argument('--schedule-js', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--commit', required=True)
    ap.add_argument('--dirty', action='store_true')
    ap.add_argument('--share', default='')
    ap.add_argument('--base-url', default='')
    ap.add_argument('--trees', default='')
    ap.add_argument('--force-stale', action='store_true')
    a = ap.parse_args()

    table = json.load(open(a.schedule))
    duel = json.load(open(os.path.join(a.duel, 'site.json')))
    if duel.get('mode') != 'duel':
        sys.exit('make_live.py: %s is not a duel site' % a.duel)
    have = set(duel['variants']['variants'])
    missing = sorted({g['variant'] for g in table['matches']} - have)
    if missing:
        sys.exit('make_live.py: the table plays games the duel site does not have: ' + ', '.join(missing))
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
    js = hashed_copy(a.schedule_js, a.out)
    share = hashed_copy(a.share, a.out) if a.share and os.path.isfile(a.share) else None

    manifest = {'commit': a.commit, 'dirty': a.dirty, 'repo': REPO, 'stage': 'stage.html', 'schedule': table, 'share': share}
    page = open(a.page, encoding='utf-8').read()
    for needle in (PLACEHOLDER, SCHED_JS, SHARE):
        if page.count(needle) != 1:
            sys.exit('make_live.py: %r is missing from %s' % (needle[:40], a.page))
    tags = ''
    if share:
        url = (a.base_url.rstrip('/') + '/' if a.base_url else '') + share
        tags = ('<meta property="og:image" content="%s">\n<meta property="og:image:width" content="1200">\n'
                '<meta property="og:image:height" content="630">\n<meta name="twitter:card" content="summary_large_image">' % url)
    page = page.replace(SHARE, tags).replace(SCHED_JS, '<script src="%s"></script>' % js)
    page = page.replace(PLACEHOLDER, 'window.ACLIVE = ' + json.dumps(manifest, sort_keys=True, separators=(',', ':')) + ';')
    with open(os.path.join(a.out, 'index.html'), 'w', encoding='utf-8') as f:
        f.write(page)
    with open(os.path.join(a.out, 'site.json'), 'w') as f:
        json.dump({k: v for k, v in manifest.items() if k != 'schedule'} | {'mode': 'live', 'matches': len(table['matches'])}, f, indent=1, sort_keys=True)
    print('   live site %s (commit %s%s): %d matches in the table, page %d bytes, share image %s' % (
        a.out, a.commit[:12], ', DIRTY TREE' if a.dirty else '', len(table['matches']), len(page.encode()), share or 'none'))


if __name__ == '__main__':
    main()
