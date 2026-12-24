#!/usr/bin/env python3
"""Ask Claude to review one clip from still pictures: contact sheets with the game time printed on every picture.

  stills.py sheets --clip <clip-small.mp4> --out <dir>          # sheet-NN.jpg: 5x5 pictures of 384x216, one per frame
  stills.py ask --sheets <dir> --prompt prompt.txt --out <dir> --tag <run> [--model claude-opus-5-6]

`ask` starts a fresh `claude -p` in an empty directory with no tools, no MCP servers, no project settings and its own
system prompt; the pictures and the prompt arrive as one message, so it sees nothing else. It is paid from the
Claude plan, not from the video model's cap.
"""
import argparse, base64, glob, json, os, subprocess, sys, tempfile, time

NOTE = ('\n\nHow you see the recording: instead of the video you get contact sheets, in order. Each sheet holds 25 pictures '
        'in rows, left to right and top to bottom, two pictures per second of the game; the game time in seconds is printed '
        'in the top left corner of every picture.')

def sheets(a):
    os.makedirs(a.out, exist_ok=True)
    for f in glob.glob(os.path.join(a.out, 'sheet-*.jpg')):
        os.remove(f)
    vf = ("scale=384:216:flags=lanczos,drawtext=text='%{eif\\:floor(t)\\:d}.%{eif\\:mod(floor(t*10)\\,10)\\:d}s':x=4:y=3:fontsize=20:"
          "fontcolor=white:box=1:boxcolor=black@0.65:boxborderw=3,tile=5x5")
    subprocess.check_call(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-i', a.clip, '-vf', vf, '-q:v', '3', '-fps_mode', 'passthrough',
                           os.path.join(a.out, 'sheet-%02d.jpg')])
    print('stills: %d sheets in %s' % (len(glob.glob(os.path.join(a.out, 'sheet-*.jpg'))), a.out))

def ask(a):
    files = sorted(glob.glob(os.path.join(a.sheets, 'sheet-*.jpg')))
    if not files:
        sys.exit('stills: no sheets in ' + a.sheets)
    content = []
    for f in files:
        content.append({'type': 'image', 'source': {'type': 'base64', 'media_type': 'image/jpeg', 'data': base64.b64encode(open(f, 'rb').read()).decode()}})
    content.append({'type': 'text', 'text': open(a.prompt).read() + NOTE})
    msg = json.dumps({'type': 'user', 'message': {'role': 'user', 'content': content}}) + '\n'
    os.makedirs(a.out, exist_ok=True)
    t0 = time.time()
    with tempfile.TemporaryDirectory(prefix='stills-') as empty:
        p = subprocess.run(['claude', '-p', '--model', a.model, '--tools', '', '--strict-mcp-config', '--setting-sources', '',
                            '--system-prompt', 'You review recordings of a game and answer exactly in the form asked for.',
                            '--input-format', 'stream-json', '--output-format', 'stream-json', '--verbose', '--no-session-persistence'],
                           input=msg, capture_output=True, text=True, cwd=empty, timeout=1800)
    result = None
    for line in p.stdout.splitlines():
        try:
            o = json.loads(line)
        except ValueError:
            continue
        if o.get('type') == 'result':
            result = o
    base = os.path.join(a.out, a.tag)
    if not result:
        open(base + '.error.txt', 'w').write(p.stdout[-4000:] + '\n---\n' + p.stderr[-4000:])
        sys.exit('stills: no result from claude (exit %d), see %s.error.txt' % (p.returncode, base))
    open(base + '.answer.txt', 'w').write(result.get('result') or '')
    meta = {k: result.get(k) for k in ('is_error', 'duration_ms', 'num_turns', 'total_cost_usd', 'usage', 'modelUsage')}
    meta['sheets'] = len(files); meta['seconds'] = round(time.time() - t0, 1)
    json.dump(meta, open(base + '.meta.json', 'w'), indent=1)
    print('stills: %s: %d sheets, %.0f s, list-price $%s, error=%s' % (a.tag, len(files), time.time() - t0, result.get('total_cost_usd'), result.get('is_error')))

ap = argparse.ArgumentParser()
sub = ap.add_subparsers(dest='cmd', required=True)
s1 = sub.add_parser('sheets'); s1.add_argument('--clip', required=True); s1.add_argument('--out', required=True)
s2 = sub.add_parser('ask'); s2.add_argument('--sheets', required=True); s2.add_argument('--prompt', required=True)
s2.add_argument('--out', required=True); s2.add_argument('--tag', required=True); s2.add_argument('--model', default='claude-opus-5-6')
a = ap.parse_args()
{'sheets': sheets, 'ask': ask}[a.cmd](a)
