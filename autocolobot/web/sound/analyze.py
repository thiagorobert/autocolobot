#!/usr/bin/env python3
"""The ear-proxy checks (numpy + ffmpeg), on a sound pack's WAVs or on a recorded mix.

  analyze.py pack DIR [--png OUT_DIR]     DIR = build_sounds.py --keep-wav output (DIR/wav/*.wav, DIR/sounds.json)
      per sound: loudness against its category's target, peak, spectral centroid, the share of energy in five
      bands (<120 Hz, 120-500, 500-2k, 2k-6k, >6k), and its nearest neighbour in the category (distinctness:
      1 - cosine similarity of log band-energy-over-time features; under ~0.1 two sounds are hard to tell apart).
      --png: a spectrogram per category (the sounds side by side) for the eye.
  analyze.py mix FILE.wav [--png OUT.png]
      a recorded mix: peak, clipped samples, loudness (whole / loudest 3 s / quietest 3 s = dynamic range),
      band shares, crest factor, left-right balance; --png: its waveform over its spectrogram.
"""
import json
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import audiolib as al  # noqa: E402
from build_sounds import CAT_OF, TARGET  # noqa: E402


def features(x, rate, frames=12, bands=16):
    """Log energy in `bands` log-spaced bands x `frames` equal time slices, flattened and mean-removed."""
    x = al.mono(x)
    edges = np.geomspace(60, min(12000, rate / 2 - 1), bands + 1)
    out = []
    for seg in np.array_split(x, frames):
        if len(seg) < 16:
            out.append(np.full(bands, -12.0))
            continue
        p = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
        f = np.fft.rfftfreq(len(seg), 1.0 / rate)
        out.append([np.log10(p[(f >= lo) & (f < hi)].sum() / len(seg) + 1e-12) for lo, hi in zip(edges[:-1], edges[1:])])
    v = np.maximum(np.array(out).ravel(), -9.0)
    return v - v.mean()


def spectrogram(wavs, png, title=''):
    """ffmpeg: the files back to back (0.15 s of silence between), one spectrogram picture."""
    inputs, parts = [], []
    for i, w in enumerate(wavs):
        inputs += ['-i', w]
        parts.append('[%d:a]aresample=44100,aformat=channel_layouts=mono,apad=pad_dur=0.15[a%d]' % (i, i))
    graph = ';'.join(parts) + ';' + ''.join('[a%d]' % i for i in range(len(wavs))) + \
        'concat=n=%d:v=0:a=1,showspectrumpic=s=1400x420:legend=1:scale=log:fscale=log:drange=90' % len(wavs)
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y'] + inputs + ['-filter_complex', graph, png], check=True)


def pack(d, png_dir):
    rep = {str(r['id']): r for r in json.load(open(os.path.join(d, 'sounds.json')))['report']}
    by_cat, rows = {}, []
    for name in sorted(os.listdir(os.path.join(d, 'wav'))):
        if not name.startswith('sound'):
            continue
        i = int(name[5:8])
        x, rate = al.read_wav(os.path.join(d, 'wav', name))
        cat = CAT_OF.get(i, 'ambient')
        by_cat.setdefault(cat, []).append((i, features(x, rate), os.path.join(d, 'wav', name)))
        rows.append((i, cat, rep[str(i)]['src'], len(al.mono(x)) / rate, al.loudness(x, rate), al.db(al.peak(x)), al.centroid(x, rate), al.band_energies(x, rate)))
    near = {}
    for cat, items in by_cat.items():
        for i, f, _ in items:
            best = (9.0, None)
            for j, g, _ in items:
                if j != i:
                    dist = 1 - float(f @ g / (np.linalg.norm(f) * np.linalg.norm(g) + 1e-12))
                    best = min(best, (dist, j))
            near[i] = best
    print('%4s %-9s %-5s %6s %7s %6s %6s %7s  %-29s %s' % ('id', 'cat', 'src', 'sec', 'loud', 'target', 'peak', 'centr', 'bands% <120 <500 <2k <6k >6k', 'nearest (distance)'))
    for i, cat, src, sec, loud, pk, cen, be in rows:
        print('%4d %-9s %-5s %6.2f %7.1f %6.1f %6.1f %7.0f  %5.0f %5.0f %5.0f %5.0f %5.0f   %s' % (
            i, cat, src, sec, loud, TARGET[cat], pk, cen, *(100 * b for b in be),
            '%s (%.2f)%s' % (near[i][1], near[i][0], '  <-- alike' if near[i][0] < 0.1 else '') if near[i][1] is not None else '-'))
    if png_dir:
        os.makedirs(png_dir, exist_ok=True)
        for cat, items in by_cat.items():
            spectrogram([w for _, _, w in sorted(items)], os.path.join(png_dir, 'pack-%s.png' % cat))
            print('spectrogram %s: sounds %s' % (os.path.join(png_dir, 'pack-%s.png' % cat), ' '.join(str(i) for i, _, _ in sorted(items))))


def mix(path, png):
    x, rate = al.read_wav(path)
    m = al.mono(x)
    w = int(3 * rate)
    y = al.a_weighted(m, rate)
    c = np.concatenate(([0.0], np.cumsum(y ** 2)))
    win = np.sqrt(np.maximum(c[w:] - c[:-w], 1e-20) / w) if len(y) > w else np.array([np.sqrt(np.mean(y ** 2))])
    clipped = int(np.sum(np.abs(x) >= 0.999))
    rms = np.sqrt(np.mean(m ** 2))
    out = {'file': path, 'seconds': round(len(m) / rate, 2), 'peak_db': round(al.db(al.peak(x)), 2), 'clipped_samples': clipped,
           'loud_db': round(al.db(np.sqrt(np.mean(y ** 2))), 1), 'loudest3s_db': round(al.db(win.max()), 1),
           'quietest3s_db': round(al.db(win.min()), 1), 'crest_db': round(al.db(al.peak(m)) - al.db(rms), 1),
           'bands_pct': [round(100 * b) for b in al.band_energies(m, rate)], 'centroid_hz': round(al.centroid(m, rate))}
    if x.ndim == 2:
        l, r = np.sqrt(np.mean(x[:, 0] ** 2)), np.sqrt(np.mean(x[:, 1] ** 2))
        out['lr_balance_db'] = round(al.db(l) - al.db(r), 2)
        out['lr_correlation'] = round(float(np.corrcoef(x[:, 0], x[:, 1])[0, 1]), 2) if rms > 0 else None
    print(json.dumps(out))
    if png:
        subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-i', path, '-filter_complex',
                        '[0:a]asplit[a][b];[a]showwavespic=s=1400x200:split_channels=1:colors=0x66ccff|0xffaa66[w];'
                        '[b]showspectrumpic=s=1400x420:legend=0:scale=log:fscale=log:drange=90[s];[w][s]vstack', png], check=True)


if __name__ == '__main__':
    a = sys.argv[1:]
    png = a[a.index('--png') + 1] if '--png' in a else None
    if len(a) >= 2 and a[0] == 'pack':
        pack(a[1], png)
    elif len(a) >= 2 and a[0] == 'mix':
        mix(a[1], png)
    else:
        sys.exit(__doc__)
