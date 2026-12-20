#!/usr/bin/env python3
"""Build the web sound pack (called by build.sh sound).

  build_sounds.py --stock <data>/sounds --out DIR [--only-stock] [--keep-wav]

For every SoundType (sound000..082) and the page's own extras: take the synthesized sound (synth.py,
original, generated here) if there is one, else the stock Colobot WAV; bring it to its category's loudness
(audiolib.loudness: A-weighted RMS of the loudest 0.3 s) with a peak ceiling; encode Ogg Vorbis; and
concatenate everything into one file:

  DIR/sounds.bin     the Ogg files, back to back
  DIR/sounds.json    {"sounds": {"<id>": [offset, length]}, "music": {"<name>": "<file>"}, "report": [...]}
  DIR/music-*.ogg    the music (fetched by the page only when the sound is switched on)
  DIR/wav/           with --keep-wav: the normalised WAVs (for analysis; not shipped)

The category table mirrors acsound.js (CAT_OF); targets are in dB (full scale), so the mixer's bus gains
start from equal-loudness material.
"""
import argparse
import json
import os
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import audiolib as al  # noqa: E402

CATS = {
    'weapon': [25, 49, 78],
    'explosion': [2, 33, 56, 57, 58, 76],
    'impact': [1, 50, 53, 54, 55, 65, 75, 79, 80],
    'shield': [48, 51],
    'engine': [3, 4, 6, 7, 8, 32, 46, 47, 71, 81],
    'building': [10, 11, 15, 16, 17, 18, 19, 24, 30, 38, 40, 42, 43, 44, 74],
    'creature': [20, 34, 35, 36, 37, 45, 66],
    'human': [5, 12, 13, 26, 27, 28, 59, 60, 63, 69, 70],
    'ambient': [21, 23, 39, 67, 77],
    'ui': [0, 9, 14, 22, 29, 31, 41, 52, 61, 62, 64, 68, 72, 73, 82],
    'stinger': [100, 101],
    'bed': [102],
}
CAT_OF = {i: c for c, ids in CATS.items() for i in ids}
# Loudness target (dB, audiolib.loudness) and peak ceiling (dBFS) per category.
TARGET = {'weapon': -17.0, 'explosion': -15.0, 'impact': -18.0, 'shield': -19.0, 'engine': -20.0, 'building': -20.0,
          'creature': -19.0, 'human': -20.0, 'ambient': -21.0, 'ui': -20.0, 'stinger': -17.0, 'bed': -24.0}
PEAK_DB = -1.0
# Per-sound trims (dB) after the category target: stock loops that are nearly all sub-bass (the derrick, the
# building rumble, the repair hum) reach the target only by a level that swamps the mix's lows.
TRIM_DB = {15: -8.0, 18: -6.0, 38: -6.0}
MUSIC_TARGET = -18.0   # the loudest 3 s
# Vorbis quality: loops and long beds lower, transients higher.
QUALITY = {'weapon': 4, 'explosion': 4, 'impact': 4, 'stinger': 4, 'music': 3}
N_STOCK = 83


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--stock', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--only-stock', action='store_true')
    ap.add_argument('--keep-wav', action='store_true')
    a = ap.parse_args()

    synth = None
    if not a.only_stock:
        try:
            import synth
        except ImportError:
            synth = None
    made = synth.sounds() if synth else {}          # {id: (array, rate)}
    music = synth.music() if synth and hasattr(synth, 'music') else {}   # {name: (array[n,2], rate)}

    os.makedirs(a.out, exist_ok=True)
    wav_dir = os.path.join(a.out, 'wav')
    if a.keep_wav:
        os.makedirs(wav_dir, exist_ok=True)
    blob, index, report = bytearray(), {}, []
    with tempfile.TemporaryDirectory() as tmp:
        ids = sorted(set(range(N_STOCK)) | set(made))
        for i in ids:
            cat = CAT_OF.get(i, 'ambient')
            if i in made:
                x, rate = made[i]
                src = 'synth'
            else:
                path = os.path.join(a.stock, 'sound%03d.wav' % i)
                if not os.path.isfile(path):
                    continue
                x, rate = al.read_wav(path)
                x = x - np.mean(x, axis=0)           # the 8-bit stock files carry a DC offset
                src = 'stock'
            before = al.loudness(x, rate)
            gain = 10 ** ((TARGET[cat] + TRIM_DB.get(i, 0.0) - before) / 20)
            pk = al.peak(x) * gain
            ceiling = 10 ** (PEAK_DB / 20)
            if pk > ceiling:
                gain *= ceiling / pk
            x = x * gain
            wav = os.path.join(wav_dir if a.keep_wav else tmp, 'sound%03d.wav' % i)
            ogg = os.path.join(tmp, 'sound%03d.ogg' % i)
            al.write_wav(wav, x, rate)
            al.encode_vorbis(wav, ogg, QUALITY.get(cat, 2))
            data = open(ogg, 'rb').read()
            index[str(i)] = [len(blob), len(data)]
            blob += data
            report.append({'id': i, 'cat': cat, 'src': src, 'rate': rate, 'seconds': round(len(x) / rate, 3),
                           'loud_in': round(before, 1), 'loud': round(al.loudness(x, rate), 1),
                           'peak': round(al.db(al.peak(x)), 1), 'centroid': round(al.centroid(x, rate)), 'bytes': len(data)})
        music_files = {}
        for name, (x, rate) in music.items():
            wav = os.path.join(wav_dir if a.keep_wav else tmp, 'music-%s.wav' % name)
            ogg = os.path.join(a.out, 'music-%s.ogg' % name)
            g = 10 ** ((MUSIC_TARGET - al.loudness(x, rate, 3.0)) / 20)
            x = x * min(g, 10 ** (PEAK_DB / 20) / al.peak(x))
            al.write_wav(wav, x, rate)
            al.encode_vorbis(wav, ogg, QUALITY['music'])
            music_files[name] = os.path.basename(ogg)
            report.append({'id': 'music-' + name, 'cat': 'music', 'src': 'synth', 'rate': rate, 'seconds': round(len(x) / rate, 1),
                           'loud': round(al.loudness(x, rate, 3.0), 1), 'peak': round(al.db(al.peak(x)), 1),
                           'bytes': os.path.getsize(ogg)})
    with open(os.path.join(a.out, 'sounds.bin'), 'wb') as f:
        f.write(blob)
    with open(os.path.join(a.out, 'sounds.json'), 'w') as f:
        json.dump({'sounds': index, 'music': music_files, 'report': report}, f, indent=1, sort_keys=True)
    n_synth = sum(1 for r in report if r['src'] == 'synth' and r['cat'] != 'music')
    print('   sound pack: %d sounds (%d synthesized, %d stock), %d bytes; music: %s' % (
        len(index), n_synth, len(index) - n_synth, len(blob),
        ', '.join('%s %d bytes' % (n, os.path.getsize(os.path.join(a.out, f))) for n, f in music_files.items()) or 'none'))


if __name__ == '__main__':
    main()
