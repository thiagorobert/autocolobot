"""Small audio helpers for the web sound pack (numpy only): WAV in/out, loudness, resampling."""
import subprocess
import wave

import numpy as np


def read_wav(path):
    """-> (float64 array [n] or [n, ch] in -1..1, rate). PCM 8/16/24/32 bit."""
    with wave.open(path, 'rb') as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 1:
        x = (np.frombuffer(raw, dtype=np.uint8).astype(np.float64) - 128.0) / 128.0
    elif width == 2:
        x = np.frombuffer(raw, dtype='<i2').astype(np.float64) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        x = np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float64) / float(1 << 23)
    else:
        x = np.frombuffer(raw, dtype='<i4').astype(np.float64) / float(1 << 31)
    if ch > 1:
        x = x.reshape(-1, ch)
    return x, rate


def write_wav(path, x, rate):
    """float array [n] or [n, ch] -> 16-bit PCM (TPDF dither)."""
    x = np.asarray(x, dtype=np.float64)
    rng = np.random.default_rng(12345)
    d = (rng.random(x.shape) - rng.random(x.shape)) / 32768.0
    y = np.clip(np.round((x + d) * 32767.0), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1 if y.ndim == 1 else y.shape[1])
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(y.tobytes())


def mono(x):
    return x if x.ndim == 1 else x.mean(axis=1)


def a_weight(f):
    """A-weighting gain (linear) at frequencies f (Hz)."""
    f2 = np.maximum(f, 1e-9) ** 2
    ra = (12194.0 ** 2 * f2 * f2) / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194.0 ** 2))
    return ra * 10 ** (2.0 / 20)


def a_weighted(x, rate):
    """The signal through an A-weighting filter (FFT, zero phase)."""
    x = mono(x)
    n = len(x)
    if n == 0:
        return x
    spec = np.fft.rfft(x)
    return np.fft.irfft(spec * a_weight(np.fft.rfftfreq(n, 1.0 / rate)), n)


def db(v):
    return 20.0 * np.log10(max(float(v), 1e-12))


def loudness(x, rate, window=0.3):
    """Loudness in dB: the A-weighted RMS of the loudest `window` seconds (or of the whole sound if it is
    shorter). One number that works for 50-ms clicks and 10-s loops alike."""
    y = a_weighted(x, rate)
    n = len(y)
    w = int(window * rate)
    if n <= w or w <= 0:
        return db(np.sqrt(np.mean(y ** 2))) if n else -120.0
    c = np.concatenate(([0.0], np.cumsum(y ** 2)))
    return db(np.sqrt(np.max(c[w:] - c[:-w]) / w))


def peak(x):
    return float(np.max(np.abs(x))) if len(x) else 0.0


def band_energies(x, rate, edges=(0, 120, 500, 2000, 6000, 24000)):
    """Share of the energy in each band (sub/bass, low-mid, mid, presence, air)."""
    x = mono(x)
    p = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1.0 / rate)
    tot = p.sum() or 1.0
    return [float(p[(f >= lo) & (f < hi)].sum() / tot) for lo, hi in zip(edges[:-1], edges[1:])]


def centroid(x, rate):
    x = mono(x)
    p = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1.0 / rate)
    return float((p * f).sum() / (p.sum() or 1.0))


def encode_vorbis(wav_path, ogg_path, quality):
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-i', wav_path, '-map_metadata', '-1',
                    '-c:a', 'libvorbis', '-q:a', str(quality), '-bitexact', ogg_path], check=True)
