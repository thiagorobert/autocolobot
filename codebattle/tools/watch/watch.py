#!/usr/bin/env python3
"""Watch a duel for robots doing something dumb: record it, ask a reviewer, cross-check with the trace, write a report.

  watch.py --site <built duel dir> --seed N --out <dir> [--query 'variant=..&rules=..'] [--until 300]
           [--camera blue|red|director|ex,ey,ez,lx,ly,lz] [--ask claude] [--ask astra --yes --ledger <ledger.jsonl>]
           [--runs 2] [--detector <dumb.py>]

Nothing is asked by default: it records, keeps the trace and makes the contact sheets. --ask claude starts fresh
`claude -p` runs on the sheets (paid from the Claude plan). --ask astra uploads the small clip to OpenAI's video model
and needs --yes and a ledger: ask.py refuses a call that could pass the cap (at most $15 over the whole ledger).
--camera: blue / red = a fixed view of that team's home (the default, blue); director = the page's own camera.
A fixed view finds more: the director cuts away, and both reviewers missed a robot it showed for only 4 s.
Out: <out>/clip.mp4 (+ clip-small.mp4, clip.trace.log, clip.json), sheets/, answers/, report.md.
"""
import argparse, glob, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CAM = {'blue': '30,24,-20,3,11,-48', 'red': '30,24,20,3,11,48'}

def run(cmd, **kw):
    print('watch: ' + ' '.join(cmd[:3]) + ' ...', flush=True)
    return subprocess.run(cmd, **kw)

ap = argparse.ArgumentParser()
ap.add_argument('--site', required=True); ap.add_argument('--seed', required=True, type=int); ap.add_argument('--out', required=True)
ap.add_argument('--query', default=''); ap.add_argument('--until', default='300'); ap.add_argument('--camera', default='blue')
ap.add_argument('--ask', action='append', default=[], choices=['claude', 'astra']); ap.add_argument('--runs', type=int, default=2)
ap.add_argument('--yes', action='store_true'); ap.add_argument('--ledger'); ap.add_argument('--detector')
ap.add_argument('--node', default=os.environ.get('NODE', 'node')); ap.add_argument('--skip-record', action='store_true')
ap.add_argument('--prompt', help='a prompt file for this game (round 32): prompt.txt plus what success looks like here')
a = ap.parse_args()
out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
clip = os.path.join(out, 'clip')
if not a.skip_record:
    cmd = [a.node, os.path.join(HERE, 'record.mjs'), '--site', a.site, '--out', out, '--name', 'clip', '--seed', str(a.seed), '--until', a.until]
    if a.query: cmd += ['--query', a.query]
    if a.camera != 'director': cmd += ['--pin', CAM.get(a.camera, a.camera)]
    if run(cmd).returncode: sys.exit('watch: the recording failed')
    if run([sys.executable, os.path.join(HERE, 'stills.py'), 'sheets', '--clip', clip + '-small.mp4', '--out', os.path.join(out, 'sheets')]).returncode:
        sys.exit('watch: no contact sheets')
ans = os.path.join(out, 'answers'); os.makedirs(ans, exist_ok=True)
prompt = a.prompt or os.path.join(HERE, 'prompt.txt')
for who in a.ask:
    for n in range(1, a.runs + 1):
        tag = '%s-run%d' % (who, n)
        if who == 'claude':
            run([sys.executable, os.path.join(HERE, 'stills.py'), 'ask', '--sheets', os.path.join(out, 'sheets'), '--prompt', prompt, '--out', ans, '--tag', tag])
        else:
            if not a.ledger: sys.exit('watch: --ask astra needs --ledger (one ledger for all runs: the cap counts over it)')
            run([sys.executable, os.path.join(HERE, 'ask.py'), '--clip', clip + '-small.mp4', '--prompt', prompt, '--out', ans, '--tag', tag, '--ledger', a.ledger] + (['--yes'] if a.yes else []))
answers = sorted(glob.glob(os.path.join(ans, '*.answer.txt')))
meta = json.load(open(clip + '.json'))
lines = ['# Watch report', '', 'Game: `?%s`, camera %s, game time %.0f-%.0f s%s.' % (meta['query'], meta['camera'] + (' ' + meta['pin'] if meta.get('pin') else ''),
         meta['gameFrom'] or 0, meta['gameTo'] or 0, ', ended: ' + str(meta['result']) if meta.get('result') else ''), '']
if answers:
    cj = os.path.join(out, 'check.json')
    subprocess.run([sys.executable, os.path.join(HERE, 'check.py'), '--trace', clip + '.trace.log', '--json', cj] + answers, stdout=subprocess.DEVNULL)
    rows = []
    for path, items in json.load(open(cj)).items():
        for it in items:
            m = it['moment']; order = {'STUCK': 0, 'IDLE': 1, 'LOST': 2, 'MOVING': 3}
            t = sorted(it['trace'], key=lambda f: order[f['reading']])
            tr = ('%(reading)s: id %(id)d drove %(drove_m)s m (net %(net_m)s), pushed %(pushed_s)s s, motors off %(motors_off_s)s s, fired %(fired_s)s s' % t[0]
                  + (', ran into ' + ', '.join(t[0]['ran_into']) if t[0]['ran_into'] else '') + (', lost at %s' % t[0]['lost_at'] if t[0]['lost_at'] else '')) if t else 'no such robot then'
            rows.append((float(m.get('start_s', 0)), os.path.basename(path)[:-11], m, tr))
    lines += ['## What the reviewers saw, by game time (the trace column is a reading, not a verdict)', '',
              '| Time (s) | Run | Robot | Sure | What | Trace |', '|---|---|---|---|---|---|']
    for s, tag, m, tr in sorted(rows, key=lambda r: r[0]):
        lines.append('| %s-%s | %s | %s | %s | %s | %s |' % (m.get('start_s'), m.get('end_s'), tag, m.get('robot'), m.get('confidence'), str(m.get('what')).replace('|', '/'), tr))
    lines.append('')
else:
    lines += ['No reviewer was asked (--ask claude, or --ask astra --yes --ledger <file>).', '']
if a.detector:
    d = subprocess.run([sys.executable, a.detector, clip + '.trace.log', '--list'], capture_output=True, text=True).stdout
    lines += ['## The trace detector', '', '```'] + [l for l in d.splitlines() if l.startswith('clip.trace') or l.startswith('==')] + ['```', '']
open(os.path.join(out, 'report.md'), 'w').write('\n'.join(lines))
print('watch: ' + os.path.join(out, 'report.md'))
