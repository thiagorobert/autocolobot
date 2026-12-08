#!/usr/bin/env python3
"""Excitement metrics for one or more colobot game logs (Volcano Arena or Tropica).

Needs the engine's periodic status line (robotmain.cpp, Autocolobot mod, every 10 game-s):
    [INFO]: ACSTATUS t=<gametime> ts=<n> ws=<n> ants=<n> queens=<n> tsh=<f> qsh=<f> me=<n>

Kill / loss lines in the log carry no timestamp, so every event is binned to the ACSTATUS
line that precedes it (10 game-s resolution).

Per game it prints:
  outcome   WIN / LOSE / TIMEOUT (from "YOU WIN", "YOU LOSE", "TIMEDOUT"/no ending)
  dur       game-minutes from the first to the last status line
  real      real seconds (from a trailing "DONE:"/"TIMEDOUT:" line or a sidecar .time file)
  kills     "Ant fatally wounded" count;  qk = "Alien Queen killed";  lost = "Bot destroyed"
  qdead     game-minute at which the last queen died (blank if any survived)
  deadair   longest stretch (game-min) with no kill, no queen kill and no bot loss,
            including the stretch from the last event to the end of the game
  post_q    longest dead air after the last queen died (game-min)
  lead      lead changes of the advantage curve A(t) = bots_frac - enemy_frac, where
            bots_frac = (ts+ws)/(ts0+ws0) and enemy_frac = (ants + 10*queens)/(ants0 + 10*queens0).
            A sign flip counts only once A crosses +-0.05 (hysteresis).
  margin    final bots alive (ts+ws) / ants alive at the end
  fps       median frame rate over the ACSTATUS "fps=" fields (binary 70fdddb+; blank before).
            CBOT runs 100 instructions per frame, so fps sets how fast scripts think.
  conc      "!" if run_volcano.sh logged "CONCURRENT:" (another colobot ran alongside: exclude)

Usage: python3 excite.py [--tsv] <log> [<log> ...]
"""
import os
import re
import sys

RE_STATUS = re.compile(r'ACSTATUS t=([\d.]+) ts=(\d+) ws=(\d+) ants=(\d+) queens=(\d+) '
                       r'tsh=([\d.]+) qsh=([\d.]+)(?: me=(\d+))?')
EVENTS = {
    'kill': 'msg: Ant fatally wounded',
    'qkill': 'msg: Alien Queen killed',
    'lost': 'msg: Bot destroyed',
}
RE_FPS = re.compile(r' fps=(\d+)')
HYST = 0.05
QUEEN_W = 10


def score(path):
    status = []          # (t, ts, ws, ants, queens, tsh, qsh)
    events = []          # (kind, t_bin)
    outcome = None
    real = None
    script_err = 0
    pending = []         # events seen before the first status line
    fps = []
    conc = False
    with open(path, errors='replace') as f:
        for line in f:
            m = RE_STATUS.search(line)
            if m:
                st = (float(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)),
                      int(m.group(5)), float(m.group(6)), float(m.group(7)))
                status.append(st)
                mf = RE_FPS.search(line)
                if mf and int(mf.group(1)) > 0:
                    fps.append(int(mf.group(1)))
                for k in pending:
                    events.append((k, st[0]))
                pending = []
                continue
            for kind, needle in EVENTS.items():
                if needle in line:
                    if status:
                        events.append((kind, status[-1][0]))
                    else:
                        pending.append(kind)
            if 'YOU WIN' in line:
                outcome = 'WIN'
            elif 'YOU LOSE' in line:
                outcome = 'LOSE'
            elif line.startswith('TIMEDOUT:'):
                outcome = outcome or 'TIMEOUT'
                real = float(line.split()[1])
            elif line.startswith('DONE:'):
                real = float(line.split()[1])
            if 'autocolobot: script error' in line:
                script_err += 1
            if line.startswith('CONCURRENT:'):
                conc = True
    if outcome is None:
        outcome = 'TIMEOUT'
    timef = os.path.splitext(path)[0] + '.time'
    if real is None and os.path.exists(timef):
        try:
            real = float(open(timef).read().split()[0])
        except (ValueError, IndexError):
            pass
    if not status:
        return {'file': os.path.basename(path), 'outcome': outcome, 'error': 'no ACSTATUS lines'}

    t0, t_end = status[0][0], status[-1][0]
    ev_t = sorted(t for _, t in events)
    marks = [t0] + ev_t + [t_end]
    deadair = max(b - a for a, b in zip(marks, marks[1:])) if len(marks) > 1 else 0.0

    qkill_t = [t for k, t in events if k == 'qkill']
    q0 = status[0][4]
    qdead = None
    post_q = None
    if q0 and len(qkill_t) >= q0:
        qdead = max(qkill_t)
        after = [qdead] + [t for t in ev_t if t > qdead] + [t_end]
        post_q = max(b - a for a, b in zip(after, after[1:])) if len(after) > 1 else 0.0

    b0 = max(1, status[0][1] + status[0][2])
    e0 = max(1, status[0][3] + QUEEN_W * status[0][4])
    sign, leads, curve = 0, 0, []
    for t, ts, ws, ants, queens, tsh, qsh in status:
        a = (ts + ws) / b0 - (ants + QUEEN_W * queens) / e0
        curve.append(a)
        s = 1 if a > HYST else (-1 if a < -HYST else 0)
        if s and sign and s != sign:
            leads += 1
        if s:
            sign = s
    last = status[-1]
    return {
        'file': os.path.basename(path),
        'outcome': outcome,
        'dur': (t_end - t0) / 60,
        'real': real,
        'kills': sum(1 for k, _ in events if k == 'kill'),
        'qk': len(qkill_t),
        'lost': sum(1 for k, _ in events if k == 'lost'),
        'qdead': None if qdead is None else (qdead - t0) / 60,
        'deadair': deadair / 60,
        'post_q': None if post_q is None else post_q / 60,
        'lead': leads,
        'a_min': min(curve), 'a_max': max(curve),
        'bots_end': last[1] + last[2],
        'ants_end': last[3],
        'queens_end': last[4],
        'script_err': script_err,
        'fps': sorted(fps)[len(fps) // 2] if fps else None,
        'conc': conc,
    }


def fmt(v, spec='.1f'):
    return '' if v is None else format(v, spec)


def main(argv):
    tsv = '--tsv' in argv
    files = [a for a in argv if a != '--tsv']
    if not files:
        print(__doc__)
        return 2
    cols = ['file', 'outcome', 'dur', 'real', 'kills', 'qk', 'lost', 'qdead', 'deadair', 'post_q',
            'lead', 'margin', 'a_min', 'a_max', 'serr', 'fps', 'conc']
    rows = []
    for p in files:
        r = score(p)
        if 'error' in r:
            rows.append([r['file'], r['outcome'], r['error']] + [''] * (len(cols) - 3))
            continue
        rows.append([r['file'], r['outcome'], fmt(r['dur']), fmt(r['real'], '.0f'), str(r['kills']),
                     str(r['qk']), str(r['lost']), fmt(r['qdead']), fmt(r['deadair']),
                     fmt(r['post_q']), str(r['lead']), '%d/%d' % (r['bots_end'], r['ants_end']),
                     fmt(r['a_min'], '+.2f'), fmt(r['a_max'], '+.2f'), str(r['script_err']),
                     fmt(r['fps'], 'd'), '!' if r['conc'] else ''])
    if tsv:
        print('\t'.join(cols))
        for r in rows:
            print('\t'.join(r))
        return 0
    w = [max(len(c), *(len(r[i]) for r in rows)) for i, c in enumerate(cols)]
    print('  '.join(c.ljust(w[i]) for i, c in enumerate(cols)))
    for r in rows:
        print('  '.join(v.ljust(w[i]) for i, v in enumerate(r)))
    print('\ndur/qdead/deadair/post_q in game-minutes; real in s; margin = bots alive / ants alive at end')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
