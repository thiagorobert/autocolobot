#!/usr/bin/env python3
"""Render a game's sound from its event log, without a browser (a preview to listen to, and material for
analyze.py mix when no page can be recorded).

  offline_mix.py GAME.log PACK_DIR OUT.wav [--speed 4] [--from S] [--seconds S] [--no-music]

GAME.log: a run with COLOBOT_SOUND_TRACE=1 (Node, headless: `ACSND play|env|stop` lines, times in game
seconds). PACK_DIR: build_sounds.py --keep-wav output. --from/--seconds: a window of real time (game time /
speed). The rules mirror acsound.js (keep the tables in step): amplitude ^ 0.35, the distance model, the
category gains, the per-sound minimum interval, music at -7 dB ducked by explosions, the wind bed. What
differs: the log has no camera, so the ear follows the action (the mean position of the shots and hits of the
5 s around each moment); voices are not capped; positions are those at the start of each sound; the master
limiter is a soft clipper.
"""
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import audiolib as al  # noqa: E402
from build_sounds import CAT_OF  # noqa: E402

RATE = 44100
CAT_DB = {'weapon': 3, 'explosion': 0, 'impact': -9, 'shield': -6, 'engine': -12, 'building': -11, 'creature': -8,
          'human': -8, 'ambient': -10, 'ui': -17}
CAT_GAP = {'weapon': 0.045, 'explosion': 0.06, 'impact': 0.05, 'shield': 0.1, 'engine': 0.0, 'building': 0.08,
           'creature': 0.08, 'human': 0.05, 'ambient': 0.1, 'ui': 0.1}
CAT_NEAR = {'explosion': 1.6, 'engine': 0.8, 'human': 0.8}
DUCKERS = {2: 1.0, 56: 0.8, 57: 1.0, 58: 0.8, 33: 0.5, 76: 0.8}
AMP_EXP, REF, MAXD, ROLLOFF, PAN = 0.35, 22.0, 320.0, 1.15, 0.9
SFX, MUSIC_DB, BED_DB, DUCK_DB = 1.8, -7.0, -6.0, -9.0


def g(db):
    return 10 ** (db / 20.0)


def load(pack, name, cache={}):
    if name not in cache:
        path = os.path.join(pack, 'wav', name)
        if not os.path.isfile(path):
            cache[name] = None
        else:
            x, rate = al.read_wav(path)
            if rate != RATE:   # linear resampling is enough for a preview
                n = int(len(x) * RATE / rate)
                pos = np.arange(n) * rate / RATE
                x = np.interp(pos, np.arange(len(x)), x) if x.ndim == 1 else np.stack([np.interp(pos, np.arange(len(x)), x[:, c]) for c in range(x.shape[1])], axis=1)
            cache[name] = x
    return cache[name]


def spatial(pos, ear, cat):
    d = float(np.linalg.norm(pos - ear))
    near, far = REF * CAT_NEAR.get(cat, 1.0), MAXD * CAT_NEAR.get(cat, 1.0)
    gain = 1.0
    if d > near:
        gain = near / (near + ROLLOFF * (d - near)) * min(1.0, max(0.0, (far - d) / (far * 0.25)))
    dx, dz = pos[0] - ear[0], pos[2] - ear[2]
    dh = np.hypot(dx, dz)
    pan = float(np.clip(dx / max(dh, REF), -1, 1)) * PAN if dh > 1 else 0.0
    return gain, pan


def main():
    a = sys.argv[1:]
    opt = lambda name, default: float(a[a.index(name) + 1]) if name in a else default
    log, pack, out = a[0], a[1], a[2]
    speed, t_from, seconds = opt('--speed', 4.0), opt('--from', 0.0), opt('--seconds', 0.0)
    voices, order = {}, []
    num = r'(-?[0-9.]+)'
    re_play = re.compile(r'ACSND play t=%s id=(\d+) snd=(\d+) pos=%s;%s;%s rel=(\d) amp=%s freq=%s loop=(\d)' % ((num,) * 6))
    re_env = re.compile(r'ACSND env t=%s id=(\d+) amp=%s freq=%s time=%s oper=(\d)' % ((num,) * 4))
    re_stop = re.compile(r'ACSND stop t=%s id=(\d+)' % num)
    t_end = 0.0
    for line in open(log, errors='replace'):
        if 'ACSND' not in line:
            continue
        m = re_play.search(line)
        if m:
            v = {'t': float(m[1]), 'snd': int(m[3]), 'pos': np.array([float(m[4]), float(m[5]), float(m[6])]), 'rel': m[7] == '1',
                 'amp': float(m[8]), 'freq': float(m[9]), 'loop': m[10] == '1', 'env': [], 'stop': None}
            voices[int(m[2])] = v
            order.append(v)
            if v['snd'] == 21 and v['loop'] and not v['rel']:   # the mixer's blast where a unit starts to burn (KILL_ON)
                order.append(dict(v, snd=56, amp=1.0, freq=1.0, loop=False, env=[], stop=None))
            t_end = max(t_end, v['t'])
            continue
        m = re_env.search(line)
        if m and int(m[2]) in voices:
            voices[int(m[2])]['env'].append((float(m[1]), float(m[3]), float(m[4]), float(m[5]), int(m[6])))
            continue
        m = re_stop.search(line)
        if m and int(m[2]) in voices:
            voices[int(m[2])]['stop'] = float(m[1])
            t_end = max(t_end, float(m[1]))
    total = t_end / speed + 4.0
    if seconds <= 0:
        seconds = total - t_from
    n = int(seconds * RATE)
    mix = np.zeros((n, 2))

    # the ear follows the action
    act = [(v['t'] / speed, v['pos']) for v in order if not v['rel'] and CAT_OF.get(v['snd']) in ('weapon', 'impact', 'explosion') and v['amp'] > 0.05]
    act_t = np.array([x[0] for x in act]) if act else np.zeros(0)
    act_p = np.array([x[1] for x in act]) if act else np.zeros((0, 3))
    centre = act_p.mean(axis=0) if len(act) else np.zeros(3)

    def ear_at(t):
        if not len(act):
            return centre
        sel = np.abs(act_t - t) < 2.5
        return act_p[sel].mean(axis=0) if sel.any() else act_p[np.argmin(np.abs(act_t - t))]

    def put(start_s, mono, gain, pan):
        i = int(round((start_s - t_from) * RATE))
        if i < 0:
            mono, i = mono[-i:], 0
        mono = mono[:max(0, n - i)]
        if len(mono):
            mix[i:i + len(mono), 0] += mono * gain * np.sqrt(0.5 * (1 - pan)) * 1.414
            mix[i:i + len(mono), 1] += mono * gain * np.sqrt(0.5 * (1 + pan)) * 1.414

    last, ducks, counts = {}, [], {}
    for v in order:
        cat = CAT_OF.get(v['snd'], 'ambient')
        buf = load(pack, 'sound%03d.wav' % v['snd'])
        t0 = v['t'] / speed
        if buf is None or t0 > t_from + seconds:
            continue
        sg, pan = (1.0, 0.0) if v['rel'] else spatial(v['pos'], ear_at(t0), cat)
        bus = g(CAT_DB.get(cat, -10)) * SFX
        if not v['loop']:
            if v['amp'] < 0.004 or t0 + 12 < t_from:
                continue
            level = v['amp'] ** AMP_EXP * sg
            if level * g(CAT_DB.get(cat, -10)) < 0.003 or t0 - last.get(v['snd'], -9) < CAT_GAP.get(cat, 0.05):
                continue
            last[v['snd']] = t0
            x = buf
            if abs(v['freq'] - 1) > 1e-3:
                x = np.interp(np.arange(0, len(buf) - 1, max(v['freq'], 0.05)), np.arange(len(buf)), buf)
            put(t0, x, level * bus, pan)
            counts[cat] = counts.get(cat, 0) + 1
            if v['snd'] in DUCKERS and level > 0.12:
                ducks.append((t0, DUCKERS[v['snd']] * min(1.0, max(0.3, level * 3))))
            continue
        # a loop: its envelope queue as (game time, amplitude, frequency) breakpoints
        pts, t, amp, freq, end = [(v['t'], v['amp'], v['freq'])], v['t'], v['amp'], v['freq'], v['stop']
        horizon = (end if end is not None else t_end) + 0.01
        for te, fa, ff, dur, oper in v['env']:
            t = max(t, te)
            if t >= horizon:
                break
            pts.append((t, amp, freq))
            if oper == 3:      # SOPER_LOOP: the ramp repeats until the voice is stopped
                while t < horizon and dur > 0:
                    pts.append((t, amp, freq)); pts.append((t + dur, fa, ff)); t += dur
                break
            t += dur
            amp, freq = fa, ff
            pts.append((t, amp, freq))
            if oper == 2:      # SOPER_STOP
                end = t if end is None else min(end, t)
                break
        if end is None:
            end = t_end
        r0, r1 = max(t0, t_from), min(end / speed, t_from + seconds)
        if r1 - r0 < 0.01:
            continue
        tt = np.arange(int((r1 - r0) * RATE)) / RATE + r0
        pt = np.array([p[0] / speed for p in pts])
        amp_t = np.interp(tt, pt, [p[1] for p in pts])
        freq_t = np.clip(np.interp(tt, pt, [p[2] for p in pts]), 0.05, 8)
        if amp_t.max() ** AMP_EXP * sg * g(CAT_DB.get(cat, -10)) < 0.003:
            continue
        phase = np.cumsum(freq_t) % len(buf)
        x = np.interp(phase, np.arange(len(buf) + 1), np.append(buf, buf[0])) * np.maximum(amp_t, 0) ** AMP_EXP
        edge = min(len(x) // 2, int(0.012 * RATE))
        x[:edge] *= np.linspace(0, 1, edge); x[-edge:] *= np.linspace(1, 0, edge)
        put(r0, x, sg * bus, pan)
        counts[cat] = counts.get(cat, 0) + 1

    bed = load(pack, 'sound102.wav')
    if bed is not None:
        put(t_from, np.tile(bed, n // len(bed) + 1)[:n], g(BED_DB) * SFX, 0.0)
    music = None if '--no-music' in a else load(pack, 'music-duel.wav')
    if music is not None:
        idx = (np.arange(n) + int(t_from * RATE)) % len(music)
        duck = np.zeros(n)
        tt = np.arange(n) / RATE + t_from
        for td, amount in ducks:   # dip, hold 0.35 s, recover over ~0.9 s
            duck = np.minimum(duck, np.where(tt < td, 0.0, DUCK_DB * amount * np.where(tt < td + 0.35, 1.0, np.exp(-(tt - td - 0.35) / 0.3))))
        fade = np.minimum(1.0, (tt - t_from) / 1.5)
        mix += music[idx] * (g(MUSIC_DB) * 10 ** (duck / 20) * fade)[:, None]
    mix = np.where(np.abs(mix) < 0.5, mix, np.sign(mix) * (0.5 + 0.47 * np.tanh((np.abs(mix) - 0.5) / 0.47)))   # the limiter's stand-in
    al.write_wav(out, mix, RATE)
    print('offline mix: %s, %.1f s from %.1f s (game speed %g), voices by category: %s, %d music ducks' % (
        out, seconds, t_from, speed, ' '.join('%s %d' % kv for kv in sorted(counts.items())), len(ducks)))


if __name__ == '__main__':
    main()
