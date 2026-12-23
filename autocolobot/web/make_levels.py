#!/usr/bin/env python3
"""The community levels of the game page (build.sh play), one pack per level set, fetched when the player asks.

  make_levels.py --catalog mods/catalog.json --repo <repo root> --out <dir>

For every catalog entry with "bundle": true (its licence allows redistribution; mods/catalog.md) the files under
its "root" (a directory of the repo laid out as a Colobot mod: levels/custom/<chapter>/..., and whatever else the
mod carries) that match "include" (path prefixes; default: all) go into <out>/<id>.bin:

  gzip( uint32 LE header length | header JSON {"files": [[path, size], ...]} | the files' bytes, in that order )

and <out>/index.json lists the packs (id, title, author, licence, source, chapters, levels, bytes, rawBytes, file).
make_site.py copies them under content-hashed names and puts the list into the page's manifest; the page
(index.html, "lv") writes a pack's files under /save/mods/<id>/ and has the engine mount it (acweb_levels).
"""
import argparse, gzip, io, json, os, re, struct, sys


def pack_files(root, include):
    out = []
    for d, dirs, names in os.walk(root):
        dirs[:] = sorted(x for x in dirs if not x.startswith('.'))
        for n in sorted(names):
            rel = os.path.relpath(os.path.join(d, n), root).replace(os.sep, '/')
            if n.startswith('.') or (include and not any(rel == i or rel.startswith(i) for i in include)):
                continue
            out.append(rel)
    return out


def bmp_to_png(files, blobs):
    """The web engine reads PNG only (SDL_image is built with that one format; the stock data has no other). A level
    made for the desktop game may carry .bmp pictures (ground textures, relief and resource maps): they are stored
    again as PNG (lossless: the same pixels, the palette kept) and the level's texts name them .png."""
    n = sum(1 for f in files if f.lower().endswith('.bmp'))
    if not n:
        return files, blobs, 0
    from PIL import Image
    out_f, out_b = [], []
    for f, b in zip(files, blobs):
        if f.lower().endswith('.bmp'):
            buf = io.BytesIO()
            Image.open(io.BytesIO(b)).save(buf, 'PNG', optimize=True)
            f, b = f[:-4] + '.png', buf.getvalue()
        elif f.lower().endswith('.txt') and f.startswith('levels/'):
            b = re.sub(rb'\.bmp\b', b'.png', b, flags=re.I)
        out_f.append(f); out_b.append(b)
    return out_f, out_b, n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--catalog', required=True)
    ap.add_argument('--repo', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    cat = json.load(open(a.catalog, encoding='utf-8'))
    os.makedirs(a.out, exist_ok=True)
    index = []
    for e in cat['levels']:
        if not e.get('bundle'):
            continue
        root = os.path.join(a.repo, e['root'])
        files = pack_files(root, e.get('include'))
        chapters = sorted({f.split('/')[2] for f in files if f.startswith('levels/custom/') and f.count('/') >= 3})
        if not chapters:
            sys.exit('make_levels.py: %s has no levels/custom/<chapter>/ under %s' % (e['id'], root))
        levels = len({tuple(f.split('/')[2:4]) for f in files if f.startswith('levels/custom/') and f.endswith('/scene.txt') and f.count('/') == 4})
        blobs = [open(os.path.join(root, f), 'rb').read() for f in files]
        files, blobs, nbmp = bmp_to_png(files, blobs)
        head = json.dumps({'files': [[f, len(b)] for f, b in zip(files, blobs)]}).encode('utf-8')
        raw = struct.pack('<I', len(head)) + head + b''.join(blobs)
        buf = io.BytesIO()
        with gzip.GzipFile(fileobj=buf, mode='wb', compresslevel=9, mtime=0) as g:
            g.write(raw)
        name = e['id'] + '.bin'
        with open(os.path.join(a.out, name), 'wb') as f:
            f.write(buf.getvalue())
        index.append({'id': e['id'], 'title': e['title'], 'author': e.get('author', ''), 'licence': e['licence'],
                      'source': e.get('source', ''), 'about': e.get('about', ''), 'chapters': chapters, 'levels': levels,
                      'bytes': len(buf.getvalue()), 'rawBytes': len(raw), 'file': name})
        print('   level pack %s: %d files, %d levels in %s, %.0f kB (%.0f kB unpacked)%s'
              % (e['id'], len(files), levels, ', '.join(chapters), len(buf.getvalue()) / 1e3, len(raw) / 1e3,
                 ', %d .bmp stored as .png' % nbmp if nbmp else ''))
    with open(os.path.join(a.out, 'index.json'), 'w') as f:
        json.dump({'packs': index}, f, indent=1, sort_keys=True)


if __name__ == '__main__':
    main()
