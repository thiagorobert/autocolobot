"""Original sounds for the web sound pack, synthesized here (numpy only; deterministic: fixed seeds).

sounds() -> {SoundType id: (mono float array, rate)}   the fight's sounds: weapons, impacts, explosions,
                                                        engines, shield; the page's stingers (100 win,
                                                        101 defeat) and its wind bed (102)
music()  -> {name: (stereo float array [n, 2], rate)}  'duel': the battle track (a loop)

Everything else in the pack stays the stock Colobot sample (build_sounds.py). Loops are built to be
periodic: tones at whole numbers of cycles per loop, noise made in the frequency domain (periodic by
construction), tails wrapped around the end. Levels are set afterwards by build_sounds.py.

Recipes, in short: an explosion = a click + three noise bands that die at different speeds (the high one
first, as a real blast loses its highs) + a falling sine thump + sparse debris crackle, through a soft
clipper; a metal hit = a few inharmonic decaying modes + a click; an engine = a harmonic tone with a slow
wobble + a gear whine + shaped noise.
"""
import numpy as np

RATE = 44100


# ---- building blocks ---------------------------------------------------------------------------------
def tgrid(seconds):
    return np.arange(int(round(seconds * RATE))) / RATE


def shaped_noise(n, rng, shape):
    """Periodic noise of n samples with the magnitude response shape(f)."""
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    spec = shape(f) * np.exp(2j * np.pi * rng.random(len(f)))
    spec[0] = 0
    x = np.fft.irfft(spec, n)
    return x / (np.max(np.abs(x)) or 1.0)


def band(lo, hi, slope=2.0):
    """A band-pass magnitude shape: flat lo..hi, falling slope octaves-per-... outside (power law)."""
    def shape(f):
        f = np.maximum(f, 1.0)
        return np.minimum(1.0, (f / lo) ** slope) * np.minimum(1.0, (hi / f) ** slope)
    return shape


def fft_filter(x, shape):
    n = len(x)
    return np.fft.irfft(np.fft.rfft(x) * shape(np.fft.rfftfreq(n, 1.0 / RATE)), n)


def decay(t, tau):
    return np.exp(-t / tau)


def attack(t, a):
    return np.minimum(1.0, t / a) if a > 0 else np.ones_like(t)


def sweep(t, f0, f1, tau):
    """Sine whose frequency falls (or rises) exponentially from f0 to f1 with time constant tau."""
    f = f1 + (f0 - f1) * np.exp(-t / tau)
    return np.sin(2 * np.pi * np.cumsum(f) / RATE)


def soft(x, drive=1.0):
    return np.tanh(x * drive) / np.tanh(drive)


def fade_out(x, seconds):
    n = min(len(x), int(seconds * RATE))
    if n > 0:
        x[-n:] *= np.linspace(1.0, 0.0, n) ** 2
    return x


def norm(x):
    return x / (np.max(np.abs(x)) or 1.0)


def modes(t, rng, freqs, taus, amps=None):
    """A struck object: decaying sine modes."""
    y = np.zeros_like(t)
    for i, (f, tau) in enumerate(zip(freqs, taus)):
        a = amps[i] if amps else 1.0 / (1 + i * 0.5)
        y += a * np.sin(2 * np.pi * f * t + rng.random() * 6.28) * decay(t, tau)
    return y


def crackle(n, rng, density, tau, lo=900.0, hi=6000.0):
    """Sparse impulses (debris, sparks) whose rate dies with time constant tau; band-limited."""
    t = np.arange(n) / RATE
    hits = (rng.random(n) < density / RATE * np.exp(-t / tau)).astype(float) * rng.uniform(0.3, 1.0, n)
    k = np.exp(-np.arange(int(0.004 * RATE)) / (0.0012 * RATE))
    return fft_filter(np.convolve(hits, k)[:n], band(lo, hi, 1.5))


# ---- explosions --------------------------------------------------------------------------------------
def explosion(seed, seconds, size=1.0, debris=1.0, metal=0.0, zap=0.0, wet=0.0, w=(0.9, 1.3, 0.35, 0.35), again=(0.13,), fizz=0.0):
    """w: weights of the high / mid / low noise bands and the thump; again: delays (x size) of further, smaller
    blasts; fizz: a hissing tail (a burning power cell)."""
    rng = np.random.default_rng(seed)
    t = tgrid(seconds)
    n = len(t)
    hi = shaped_noise(n, rng, band(2200, 9000, 1.5)) * decay(t, 0.10 * size) * attack(t, 0.001)
    mid = shaped_noise(n, rng, band(250, 2400, 1.2)) * decay(t, 0.30 * size) * attack(t, 0.003)
    low = shaped_noise(n, rng, band(35, 220, 2.0)) * decay(t, 0.60 * size) * attack(t, 0.008)
    thump = sweep(t, 120.0 / size ** 0.5, 34.0, 0.09 * size) * decay(t, 0.34 * size)
    y = w[0] * hi + w[1] * mid + w[2] * low + w[3] * thump
    # further, smaller blasts a moment later make it read as a break-up, not one pop
    for j, delay in enumerate(again):
        d = int(delay * (1 + 0.2 * rng.random()) * size * RATE)
        y[d:] += 0.5 / (1 + 0.4 * j) * (w[1] * mid[:n - d] + w[2] * low[:n - d] + 0.7 * w[0] * hi[:n - d])
    if fizz:
        y += fizz * shaped_noise(n, rng, band(3000, 11000, 1.5)) * decay(t, 0.5 * size) * attack(t, 0.08) * (0.7 + 0.3 * np.sin(2 * np.pi * 37 * t))
    if debris:
        y += 0.5 * debris * crackle(n, rng, 160 * size, 0.45 * size) * attack(t, 0.05)
    if metal:
        f = rng.uniform(300, 2600, 6)
        y += 0.3 * metal * modes(t, rng, f, rng.uniform(0.06, 0.28, 6)) * attack(t, 0.01)
    if zap:
        ph = np.cumsum(60 + 2400 * np.exp(-t / 0.18)) / RATE
        y += 0.4 * zap * np.sign(np.sin(2 * np.pi * ph)) * decay(t, 0.22) * (0.6 + 0.4 * np.sin(2 * np.pi * 47 * t))
    if wet:
        form = 500 + 350 * np.sin(2 * np.pi * 9 * t) * decay(t, 0.3)
        y = (1 - wet) * y + wet * 1.5 * shaped_noise(n, rng, band(250, 1500, 2.5)) * np.sin(2 * np.pi * np.cumsum(form) / RATE) * decay(t, 0.2)
    return fade_out(soft(norm(y) * 1.0, 2.2), 0.25)


# ---- impacts -----------------------------------------------------------------------------------------
def hit_blast(seed):          # a cannon shell bursting on a target
    rng = np.random.default_rng(seed)
    t = tgrid(0.42)
    n = len(t)
    y = (0.7 * shaped_noise(n, rng, band(1500, 9000, 1.5)) * decay(t, 0.025)
         + 0.9 * shaped_noise(n, rng, band(200, 1500, 1.5)) * decay(t, 0.07)
         + 0.4 * sweep(t, 230, 90, 0.04) * decay(t, 0.07)
         + 0.35 * modes(t, rng, [640, 1480, 2330, 3710], [0.07, 0.06, 0.05, 0.04])
         + 0.3 * crackle(n, rng, 220, 0.08))
    return fade_out(soft(norm(y), 2.0), 0.05)


def hit_metal(seed, freqs, taus, seconds, thud=0.5):   # armour struck
    rng = np.random.default_rng(seed)
    t = tgrid(seconds)
    n = len(t)
    y = (modes(t, rng, freqs, taus)
         + 0.8 * shaped_noise(n, rng, band(2000, 10000, 1.0)) * decay(t, 0.006)
         + thud * sweep(t, 150, 70, 0.03) * decay(t, 0.06))
    return fade_out(soft(norm(y), 1.5), 0.04)


def hit_thud(seed):
    rng = np.random.default_rng(seed)
    t = tgrid(0.3)
    y = (0.3 * sweep(t, 150, 70, 0.05) * decay(t, 0.08) + 0.9 * shaped_noise(len(t), rng, band(150, 1400, 1.5)) * decay(t, 0.035)
         + 0.3 * shaped_noise(len(t), rng, band(1500, 6000, 1.5)) * decay(t, 0.008))
    return fade_out(soft(norm(y), 1.5), 0.05)


def hit_splat(seed):          # an organic shot landing
    rng = np.random.default_rng(seed)
    t = tgrid(0.32)
    n = len(t)
    form = 1300 * np.exp(-t / 0.08) + 300
    y = (shaped_noise(n, rng, band(300, 2500, 2.0)) * np.sin(2 * np.pi * np.cumsum(form) / RATE) * decay(t, 0.07)
         + 0.6 * sweep(t, 260, 90, 0.03) * decay(t, 0.05) + 0.3 * crackle(n, rng, 300, 0.05, 500, 3000))
    return fade_out(soft(norm(y), 1.6), 0.05)


# ---- weapons -----------------------------------------------------------------------------------------
def wrap_add(buf, start, x):
    """Add x into the loop buf at start, wrapping its tail around the end."""
    idx = (start + np.arange(len(x))) % len(buf)
    np.add.at(buf, idx, x)


def cannon_loop(seed, pulses=8, period=0.062):   # the shooter's rapid-fire cannon, a loop while it fires
    rng = np.random.default_rng(seed)
    n = int(round(pulses * period * RATE))
    y = np.zeros(n)
    t = tgrid(0.11)
    for i in range(pulses):
        v = 1.0 + 0.06 * rng.standard_normal()
        p = (1.4 * shaped_noise(len(t), rng, band(1800, 9000, 1.2)) * decay(t, 0.013)
             + 1.0 * sweep(t, 1900 * v, 320, 0.014) * decay(t, 0.030)
             + 0.6 * sweep(t, 210, 80, 0.02) * decay(t, 0.028)
             + 0.25 * shaped_noise(len(t), rng, band(300, 1500, 1.5)) * decay(t, 0.035))
        wrap_add(y, int(round(i * period * RATE)), p * (0.92 + 0.08 * rng.random()))
    return soft(norm(y), 1.8)


def spit_loop(seed, seconds=0.6):   # the organic shooter's stream
    rng = np.random.default_rng(seed)
    n = int(round(seconds * RATE))
    t = np.arange(n) / RATE
    wah = 700 + 450 * np.sin(2 * np.pi * (6 / seconds) * t)
    y = shaped_noise(n, rng, band(350, 3200, 2.0)) * (0.6 + 0.4 * np.sin(2 * np.pi * np.cumsum(wah) / RATE))
    y *= 0.65 + 0.35 * np.sin(2 * np.pi * (9 / seconds) * t) ** 2
    y += 0.4 * np.sin(2 * np.pi * (84 / seconds) * t) * (0.5 + 0.5 * np.sin(2 * np.pi * (9 / seconds) * t))
    return soft(norm(y), 1.5)


def phazer(seed, seconds=1.6):   # a beam weapon: a rising charge, a held shimmering beam, a quick fall
    rng = np.random.default_rng(seed)
    t = tgrid(seconds)
    f = 180 + 260 * (1 - np.exp(-t / 0.12))
    ph = 2 * np.pi * np.cumsum(f) / RATE
    y = np.zeros_like(t)
    for k, det in ((1, 0.0), (1, 0.7), (2, 0.3), (3, -0.5), (5, 0.2)):
        y += np.sin(k * ph * (1 + det * 0.004) + 2.5 * np.sin(2 * np.pi * 31 * t) / k) / k
    y += 0.35 * shaped_noise(len(t), rng, band(2500, 9000, 1.5)) * (0.6 + 0.4 * np.sin(2 * np.pi * 23 * t))
    y *= attack(t, 0.03) * np.minimum(1.0, (seconds - t) / 0.35)
    return soft(norm(y), 1.6)


# ---- engines and shield (loops of 1 s: whole-Hz tones are periodic) --------------------------------------
def engine_loop(seed, f0, harmonics, wobble_hz, wobble, whine=0.0, whine_mult=7, noise=0.2, noise_band=(200, 3000),
                clatter_hz=0, rough=0.0):
    rng = np.random.default_rng(seed)
    n = RATE
    t = np.arange(n) / RATE
    y = np.zeros(n)
    for k in range(1, harmonics + 1):
        a = 1.0 / k ** (1.0 - rough * 0.5)
        y += a * np.sin(2 * np.pi * f0 * k * t + rng.random() * 6.28 + 0.3 * np.sin(2 * np.pi * wobble_hz * t))
    y = norm(y) * (1 - wobble + wobble * (0.5 + 0.5 * np.sin(2 * np.pi * wobble_hz * t)))
    if whine:
        y += whine * np.sin(2 * np.pi * f0 * whine_mult * t + 0.8 * np.sin(2 * np.pi * (wobble_hz * 2) * t))
    if noise:
        y += noise * shaped_noise(n, rng, band(noise_band[0], noise_band[1], 1.5)) * (0.75 + 0.25 * np.sin(2 * np.pi * wobble_hz * t))
    if clatter_hz:
        tick = shaped_noise(int(0.03 * RATE), rng, band(700, 4000, 1.5)) * decay(tgrid(0.03), 0.006)
        for i in range(clatter_hz):
            wrap_add(y, int(i * n / clatter_hz), 0.5 * tick * (0.7 + 0.3 * rng.random()))
    return soft(norm(y), 1.4)


def jet_loop(seed, lo, hi, tone, rumble):
    rng = np.random.default_rng(seed)
    n = RATE
    t = np.arange(n) / RATE
    y = shaped_noise(n, rng, band(lo, hi, 1.2)) * (0.85 + 0.15 * np.sin(2 * np.pi * 5 * t))
    y += rumble * shaped_noise(n, rng, band(80, 320, 2.0))
    y += 0.12 * np.sin(2 * np.pi * tone * t + 1.5 * np.sin(2 * np.pi * 3 * t))
    return soft(norm(y), 1.3)


def shield_loop(seed):
    rng = np.random.default_rng(seed)
    n = RATE
    t = np.arange(n) / RATE
    y = np.zeros(n)
    for f in (196, 294, 392, 588, 591, 784, 1176):
        y += np.sin(2 * np.pi * f * t + rng.random() * 6.28) * (0.7 + 0.3 * np.sin(2 * np.pi * rng.integers(2, 7) * t + rng.random() * 6.28)) / (f / 196) ** 0.6
    y = norm(y) + 0.3 * shaped_noise(n, rng, band(5000, 11000, 1.5)) * (0.5 + 0.5 * np.sin(2 * np.pi * 11 * t))
    return norm(y)


def wind_loop(seed, seconds=8):
    rng = np.random.default_rng(seed)
    n = seconds * RATE
    t = np.arange(n) / RATE
    y = np.zeros(n)
    for lo, hi, cyc in ((120, 500, 1), (300, 1100, 2), (700, 2400, 3)):
        g = 0.55 + 0.45 * np.sin(2 * np.pi * cyc / seconds * t + rng.random() * 6.28)
        y += shaped_noise(n, rng, band(lo, hi, 2.0)) * g ** 2 / (1 + cyc * 0.5)
    return norm(y)


# ---- notes (stingers and music) ------------------------------------------------------------------------
def hz(semitones_from_a4):
    return 440.0 * 2 ** (semitones_from_a4 / 12.0)


def tone(f, seconds, bright=1.0, a=0.005, tau=0.4, sustain=0.0, detune=0.0, vib=0.0):
    """A band-limited saw-ish note: harmonics k with 1/k amplitudes, the high ones dying first (a pluck when
    sustain = 0, a held brass/pad note when sustain > 0)."""
    t = tgrid(seconds)
    y = np.zeros_like(t)
    kmax = int(min(24, 0.42 * RATE / f))
    ph = 2 * np.pi * f * t
    if vib:
        ph = ph + vib * np.sin(2 * np.pi * 5.2 * t)
    for k in range(1, kmax + 1):
        env = sustain + (1 - sustain) * np.exp(-t * (1 + (k - 1) * 0.35 / bright) / tau)
        y += np.sin(k * ph) * env / k * min(1.0, bright * 6.0 / k)
        if detune:
            y += np.sin(k * ph * (1 + detune)) * env / k * min(1.0, bright * 6.0 / k)
    y *= attack(t, a)
    return fade_out(y, min(0.06, seconds / 4))


def place(buf, start_s, x, gain=1.0, pan=0.0):
    i = int(round(start_s * RATE))
    if i >= len(buf):
        return
    x = x[:len(buf) - i]
    if buf.ndim == 1:
        buf[i:i + len(x)] += gain * x
    else:
        buf[i:i + len(x), 0] += gain * x * np.sqrt(0.5 * (1 - pan))
        buf[i:i + len(x), 1] += gain * x * np.sqrt(0.5 * (1 + pan))


def stinger(win):
    y = np.zeros(int(3.2 * RATE))
    if win:   # a rising major fanfare, then the chord held
        for i, (s, d) in enumerate(((-9, 0.16), (-5, 0.16), (-2, 0.16), (3, 0.5))):
            place(y, 0.02 + i * 0.16, tone(hz(s), d + 0.25, bright=1.4, tau=0.5, sustain=0.5, detune=0.004), 0.8)
        for s in (-9, -5, -2, 3, 7):
            place(y, 0.72, tone(hz(s), 2.3, bright=1.2, a=0.02, tau=1.2, sustain=0.35, detune=0.005, vib=0.03), 0.5)
        place(y, 0.72, tone(hz(-33), 2.3, bright=0.6, a=0.01, tau=1.5, sustain=0.3), 0.9)
    else:     # a falling minor line over a low drone, and a drum
        for i, s in enumerate((-12, -14, -17, -21)):
            place(y, 0.02 + i * 0.42, tone(hz(s), 0.9, bright=0.8, a=0.02, tau=0.8, sustain=0.4, detune=0.006), 0.8)
        place(y, 0.02, tone(hz(-45), 3.0, bright=0.5, a=0.05, tau=2.5, sustain=0.5), 0.9)
        t = tgrid(0.6)
        for s in (0.02, 1.28):
            place(y, s, sweep(t, 110, 45, 0.06) * decay(t, 0.2), 1.2)
    return fade_out(soft(norm(y), 1.3), 0.5)


# ---- music -------------------------------------------------------------------------------------------
def duel_track():
    """'duel': 32 bars at 112 BPM in D minor, a loop (~69 s). Drums, an eighth-note bass, a pad, a sixteenth
    arpeggio and a lead line; four 8-bar sections (build, drive, theme, break and rise)."""
    bpm, bars = 112.0, 32
    beat = 60.0 / bpm
    bar = 4 * beat
    n = int(round(bars * bar * RATE))
    mix = np.zeros((n, 2))
    rng = np.random.default_rng(4242)
    # chords per bar (semitones from A4: root, third, fifth), 8-bar cycle: Dm Dm Bb C | Dm F C A
    D, F, A, Bb, C = -7, -4, 0, 1, -9
    chords = [(D, D + 3, D + 7), (D, D + 3, D + 7), (Bb - 12, Bb - 12 + 4, Bb - 12 + 7), (C, C + 4, C + 7),
              (D, D + 3, D + 7), (F - 12, F - 12 + 4, F - 12 + 7), (C, C + 4, C + 7), (A - 12, A - 12 + 4, A - 12 + 7)]

    tk = tgrid(0.32)
    kick = soft(sweep(tk, 150, 44, 0.035) * decay(tk, 0.13) + 0.25 * shaped_noise(len(tk), rng, band(1500, 6000)) * decay(tk, 0.004), 1.5)
    ts = tgrid(0.22)
    snare = norm(shaped_noise(len(ts), rng, band(900, 8000, 1.2)) * decay(ts, 0.055) + 0.6 * sweep(ts, 240, 170, 0.02) * decay(ts, 0.05))
    th = tgrid(0.06)
    hat = shaped_noise(len(th), rng, band(6500, 14000, 2.0)) * decay(th, 0.012)
    tho = tgrid(0.2)
    hat_open = shaped_noise(len(tho), rng, band(6000, 13000, 2.0)) * decay(tho, 0.06)

    for b in range(bars):
        sec, t0 = b // 8, b * bar
        root, third, fifth = chords[b % 8]
        full = sec in (1, 2) or (sec == 3 and b % 8 >= 6)
        # drums
        if sec != 0 or b % 8 >= 4:
            for q in range(4):
                if sec == 3 and b % 8 < 4 and q % 2:
                    continue
                place(mix, t0 + q * beat, kick, 0.5)
        if full:
            for q in (1, 3):
                place(mix, t0 + q * beat, snare, 0.6, 0.05)
        if sec == 3 and b % 8 >= 6:          # the rise: a snare roll into the loop point
            for s in range(16):
                place(mix, t0 + s * beat / 4, snare, 0.12 + 0.02 * s + (0.1 if b % 8 == 7 else 0), -0.05)
        for s in range(16):
            if sec == 0 and b % 8 < 2:
                break
            acc = 0.34 if s % 4 == 2 else 0.18 if s % 2 == 0 else 0.11
            place(mix, t0 + s * beat / 4, hat_open if (s % 8 == 6 and full) else hat, acc, 0.25)
        # bass: eighths on the root, an octave jump on the off-beats of beat 4
        for e in range(8):
            if sec == 3 and b % 8 < 4 and e % 4 not in (0, 3):
                continue
            s = root - 24 + (12 if e in (5, 7) else 0)
            place(mix, t0 + e * beat / 2, tone(hz(s), beat * 0.48, bright=1.6, tau=0.25, sustain=0.25), 0.2)
        # pad: the triad, held for the bar
        for s in (root - 12, third - 12, fifth - 12, root):
            place(mix, t0, tone(hz(s), bar * 1.02, bright=0.9, a=0.25, tau=2.0, sustain=0.7, detune=0.006),
                  0.16 if sec != 3 else 0.2, rng.uniform(-0.8, 0.8))
        # arpeggio: sixteenths up and down the chord, two octaves, panned left-right
        if sec >= 1:
            notes = [root, third, fifth, root + 12, third + 12, fifth + 12, third + 12, root + 12]
            for s in range(16):
                if sec == 3 and b % 8 < 4 and s % 2:
                    continue
                p = tone(hz(notes[(s + (b % 2) * 3) % 8] + 12), beat * 0.5, bright=1.6, tau=0.12)
                g = 0.3 if sec != 2 else 0.2
                place(mix, t0 + s * beat / 4, p, g, 0.8 if s % 2 else -0.8)
                place(mix, t0 + s * beat / 4 + beat * 0.75, p, g * 0.35, -0.8 if s % 2 else 0.8)   # echo
    # the theme (section 3, bars 16..23) and its answer (the last two bars of section 2 lead in): (beat, length, semitone)
    theme = [(0, 1.5, 5), (1.5, 0.5, 3), (2, 1, 5), (3, 1, 8), (4, 2, 7), (6, 1, 5), (7, 1, 3),
             (8, 1.5, 1), (9.5, 0.5, 3), (10, 1, 5), (11, 1, 1), (12, 3, 3), (15, 1, 0),
             (16, 1.5, 5), (17.5, 0.5, 8), (18, 1, 10), (19, 1, 12), (20, 2, 8), (22, 1, 7), (23, 1, 5),
             (24, 1.5, 3), (25.5, 0.5, 5), (26, 1, 7), (27, 1, 3), (28, 4, 4)]
    for start, length, s in theme:
        note = tone(hz(s), length * beat * 0.98, bright=1.4, a=0.015, tau=0.9, sustain=0.45, detune=0.004, vib=0.04)
        place(mix, 16 * bar + start * beat, note, 0.34, 0.1)
        place(mix, 16 * bar + start * beat + beat * 0.75, note, 0.09, -0.5)
    # master: tame the lows of the pad/bass sum, soft-clip, leave headroom
    for c in range(2):
        mix[:, c] = fft_filter(mix[:, c], lambda f: np.minimum(1.0, (np.maximum(f, 1.0) / 32.0) ** 2) * np.minimum(1.0, (15000.0 / np.maximum(f, 1.0)) ** 2))
    mix = np.tanh(mix / (np.max(np.abs(mix)) or 1.0) * 1.6) / np.tanh(1.6)
    return mix * 0.89


# ---- the tables --------------------------------------------------------------------------------------
def sounds():
    s = {
        # explosions: bot, power cell, bot + power, building, insect
        56: explosion(56, 1.9, size=0.8, debris=1.2, metal=0.9, w=(1.2, 1.2, 0.3, 0.35), again=(0.12,)),
        57: explosion(57, 2.4, size=1.0, debris=0.3, zap=1.6, fizz=0.5, w=(0.6, 1.0, 0.25, 0.5), again=()),
        58: explosion(58, 3.4, size=1.3, debris=1.2, metal=0.7, zap=0.6, w=(0.9, 1.3, 0.45, 0.4), again=(0.10, 0.27)),
        2: explosion(2, 3.6, size=1.7, debris=2.2, metal=0.2, w=(0.5, 1.2, 0.6, 0.5), again=(0.16, 0.34, 0.55)),
        33: explosion(33, 1.1, size=0.5, debris=0.3, wet=0.75, w=(0.8, 1.2, 0.2, 0.2), again=()),
        # impacts
        79: hit_blast(79),
        80: hit_splat(80),
        75: hit_metal(75, [520, 1130, 1870, 2950, 4100], [0.09, 0.08, 0.06, 0.05, 0.04], 0.3),
        53: hit_metal(53, [180, 410, 730, 1210, 1790], [0.28, 0.22, 0.16, 0.12, 0.08], 0.55, thud=1.0),
        1: hit_thud(1),
        # weapons
        25: cannon_loop(25),
        49: spit_loop(49),
        78: phazer(78),
        # engines: wheeled, tracked, special, winged, jet. The game plays its motors at 0.25-0.9 of the
        # sample's pitch (0.5 cruising), so the loops are written about an octave above where they should sound.
        6: engine_loop(6, 330, 12, 26, 0.15, whine=0.3, whine_mult=7, noise=0.15, noise_band=(400, 6000), rough=0.6),
        7: engine_loop(7, 150, 16, 18, 0.35, whine=0.08, whine_mult=6, noise=0.25, noise_band=(160, 3000), clatter_hz=36, rough=1.0),
        8: engine_loop(8, 300, 6, 6, 0.2, whine=0.3, whine_mult=5, noise=0.2, noise_band=(3000, 11000)),
        32: jet_loop(32, 1000, 7000, 960, 0.15),
        4: jet_loop(4, 360, 4800, 1800, 0.3),
        # shield
        48: shield_loop(48),
        # the page's own: stingers and the wind bed
        100: stinger(True),
        101: stinger(False),
        102: wind_loop(102),
    }
    return {i: (x, RATE) for i, x in s.items()}


def music():
    return {'duel': (duel_track(), RATE)}
