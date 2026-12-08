#!/usr/bin/env python3
"""Score the aerial autocam from a game log (needs the engine's ACCAM/ACEVT/ACPOS lines).

Usage: camstats.py [--windows] <log>...

Per game it prints:
  kills_in     deaths (ants, queens, bots) that happened inside the camera view / all deaths
               (engine-side check at the moment of death, ACEVT inview=)
  combat_in    combat-unit frames inside the view / all combat-unit frames (engine, every frame;
               a unit is "in combat" when a bot and an enemy are within 50 m)
  win10_80     share of 10-game-s windows with combat in which >= 80% of combat was in view
  pos_combat   offline cross-check from ACPOS (every 30 game-s): combat units inside the view,
               recomputed here from positions and the logged eye/look-at (vfov 1.0, 1368x768)
  bots_in      mean share of live bots in view (ACCAM bots_in)
  dist         camera distance range (CBOT m), median
  vmax         max look-at speed (m per game-s, between 2-s ACCAM samples), v95 = 95th pct
  vrel95       95th pct of look-at speed / camera distance (1/game-s): pan speed as the viewer
               sees it (a pan of one camera distance per game-s = 1.0); closer framing -> higher
  orbit        mean azimuth change (deg per game-s) from the ACCAM az= field (since v4 orbit);
               at speed 4 (~3.6x real on this host) 360/75 real s = 4.8 deg/real s ~ 1.2-1.3 deg/game-s
  cuts         hard cuts (target stayed > 250 m away for 3 game-s)
--windows also prints one line per 10 game-s window.
"""
import math
import re
import sys

ACCAM = re.compile(r"ACCAM t=([\d.]+) look=(-?\d+),(-?\d+),(-?\d+) eye=(-?\d+),(-?\d+),(-?\d+) dist=(\d+) r=(\d+) "
                   r".*?combat_in=(\d+)/(\d+) bots_in=(\d+)/(\d+) cut=(\d) cuts=(\d+)")
AZ = re.compile(r" az=(-?\d+) ")
ACEVT = re.compile(r"ACEVT t=([\d.]+) kill=(\w+) id=(\d+) x=(-?\d+) y=(-?\d+) inview=(\d)")
ACPOS = re.compile(r"ACPOS t=([\d.]+) units:(.*)\| ants:(.*)")
VFOV, ASPECT, COMBAT_R = 1.0, 1368 / 768, 50.0


def in_view(eye, look, p):
    # eye/look/p as (x, h, z) world-ish (CBOT) coordinates; up = +h
    f = [look[i] - eye[i] for i in range(3)]
    n = math.sqrt(sum(c * c for c in f)); f = [c / n for c in f]
    up = (0.0, 1.0, 0.0)
    r = [f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]]
    n = math.sqrt(sum(c * c for c in r)); r = [c / n for c in r]
    u = [r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]]
    v = [p[i] - eye[i] for i in range(3)]
    z = sum(v[i] * f[i] for i in range(3))
    if z <= 0.25:
        return False
    x = sum(v[i] * r[i] for i in range(3)) / z
    y = sum(v[i] * u[i] for i in range(3)) / z
    t = math.tan(VFOV / 2)
    return abs(x) <= t * ASPECT and abs(y) <= t


def parse_units(s):
    out = []
    for tok in s.split():
        m = re.match(r"([TWQ]?)(\d+):(-?\d+),(-?\d+),(-?\d+)", tok)
        if m:
            out.append((m.group(1) or "A", float(m.group(3)), float(m.group(4)), float(m.group(5))))
    return out


def score(path, windows=False):
    cams, evts, poss = [], [], []
    with open(path, errors="replace") as fh:
        for line in fh:
            m = ACCAM.search(line)
            if m:
                g = m.groups()
                cams.append(dict(t=float(g[0]), look=(float(g[1]), float(g[3]), float(g[2])),
                                 eye=(float(g[4]), float(g[6]), float(g[5])), dist=int(g[7]),
                                 cin=int(g[9]), ctot=int(g[10]), bin=int(g[11]), btot=int(g[12]),
                                 cut=int(g[13])))
                az = AZ.search(line)
                cams[-1]["az"] = float(az.group(1)) if az else None
                continue
            m = ACEVT.search(line)
            if m:
                evts.append((float(m.group(1)), m.group(2), int(m.group(6))))
                continue
            m = ACPOS.search(line)
            if m:
                poss.append((float(m.group(1)), parse_units(m.group(2)) + parse_units(m.group(3))))
    if not cams:
        return None
    t0 = cams[0]["t"]
    res = {"file": path.rsplit("/", 1)[-1], "dur": (cams[-1]["t"] - t0) / 60}
    res["kills_in"] = (sum(e[2] for e in evts), len(evts))
    ci = sum(c["cin"] for c in cams); ct = sum(c["ctot"] for c in cams)
    res["combat_in"] = (ci, ct)
    bshares = [c["bin"] / c["btot"] for c in cams if c["btot"]]
    res["bots_in"] = sum(bshares) / len(bshares) if bshares else float("nan")
    dists = sorted(c["dist"] for c in cams)
    res["dist"] = (dists[0], dists[len(dists) // 2], dists[-1])
    speeds, rel, dazs = [], [], []
    for a, b in zip(cams, cams[1:]):
        dt = b["t"] - a["t"]
        if dt > 0 and not b["cut"]:
            v = math.hypot(b["look"][0] - a["look"][0], b["look"][2] - a["look"][2]) / dt
            speeds.append(v)
            rel.append(v / max(1, (a["dist"] + b["dist"]) / 2))
        if dt > 0 and a.get("az") is not None and b.get("az") is not None:
            dazs.append((((b["az"] - a["az"]) + 180) % 360 - 180) / dt)
    rel.sort()
    res["vrel95"] = rel[int(0.95 * (len(rel) - 1))] if rel else 0
    res["orbit"] = sum(dazs) / len(dazs) if dazs else float("nan")
    speeds.sort()
    res["vmax"] = speeds[-1] if speeds else 0
    res["v95"] = speeds[int(0.95 * (len(speeds) - 1))] if speeds else 0
    res["cuts"] = sum(c["cut"] for c in cams)

    # 10-s windows
    wins = {}
    for c in cams:
        w = int((c["t"] - t0) // 10)
        d = wins.setdefault(w, [0, 0, 0, 0])
        d[0] += c["cin"]; d[1] += c["ctot"]
    for t, _, inv in evts:
        w = int((t - t0) // 10)
        d = wins.setdefault(w, [0, 0, 0, 0])
        d[2] += inv; d[3] += 1
    wc = [d for d in wins.values() if d[1] > 0]
    res["win10_80"] = (sum(1 for d in wc if d[0] >= 0.8 * d[1]), len(wc))

    # offline cross-check from ACPOS positions
    pin = ptot = 0
    for t, units in poss:
        cam = min(cams, key=lambda c: abs(c["t"] - t))
        if abs(cam["t"] - t) > 2.5:
            continue
        bots = [u for u in units if u[0] in "TW"]
        enem = [u for u in units if u[0] in "AQ"]
        for u in units:
            other = enem if u[0] in "TW" else bots
            if any(math.hypot(u[1] - o[1], u[2] - o[2]) < COMBAT_R for o in other):
                ptot += 1
                if in_view(cam["eye"], cam["look"], (u[1], u[3], u[2])):
                    pin += 1
    res["pos_combat"] = (pin, ptot)

    if windows:
        for w in sorted(wins):
            d = wins[w]
            print(f"  t+{w*10:5d}s combat_in {d[0]:5d}/{d[1]:5d}  kills_in {d[2]}/{d[3]}")
    return res


def pct(p):
    return f"{p[0]}/{p[1]} ({100*p[0]/p[1]:.0f}%)" if p[1] else f"{p[0]}/0 (-)"


def main(argv):
    windows = "--windows" in argv
    paths = [a for a in argv if not a.startswith("--")]
    print("file\tdur\tkills_in\tcombat_in\twin10_80\tpos_combat\tbots_in\tdist(min/med/max)\tvmax\tv95\tvrel95\torbit\tcuts")
    for p in paths:
        r = score(p, windows)
        if r is None:
            print(f"{p}\t(no ACCAM lines)")
            continue
        print(f"{r['file']}\t{r['dur']:.1f}\t{pct(r['kills_in'])}\t{pct(r['combat_in'])}\t{pct(r['win10_80'])}\t"
              f"{pct(r['pos_combat'])}\t{100*r['bots_in']:.0f}%\t{r['dist'][0]}/{r['dist'][1]}/{r['dist'][2]}\t"
              f"{r['vmax']:.1f}\t{r['v95']:.1f}\t{r['vrel95']:.2f}\t{r['orbit']:.2f}\t{r['cuts']}")


if __name__ == "__main__":
    main(sys.argv[1:])
