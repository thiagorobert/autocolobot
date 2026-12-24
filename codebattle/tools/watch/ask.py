#!/usr/bin/env python3
"""Ask a video model to review one clip (OpenAI Responses API, video_read tool), under a hard money cap.

  ask.py --clip <clip.mp4> --prompt prompt.txt --out <dir> --tag <run name> --ledger <ledger.jsonl> --yes
         [--cap 15] [--reserve 3.0] [--model gpt-6.3-astra] [--key-file ~/.config/openai-video-key] [--max-output 8000]

Off by default: without --yes it only prints what it would do and what is left under the cap.
Money: every reply's usage goes to the ledger with its cost; before a call, spent + reserve must fit under the cap
(the reserve is what one call may cost at worst; a call that fails after it was sent is booked at the reserve).
Privacy: the key is read from the key file here and sent only to api.openai.com; the clip is uploaded under the
name clip.mp4, with store=false, expires in an hour at the latest, and is deleted (and checked gone) before exit.
"""
import argparse, json, os, sys, time
import requests

API = 'https://api.openai.com/v1'
PRICE = {'short': (8.0, 0.40, 40.0), 'long': (16.0, 0.80, 60.0)}   # $ per million: input, cached input, output
LONG_FROM = 272000

def cost_of(usage):
    inp = usage.get('input_tokens', 0)
    cached = (usage.get('input_tokens_details') or {}).get('cached_tokens', 0)
    outp = usage.get('output_tokens', 0)
    p = PRICE['long' if inp > LONG_FROM else 'short']
    return ((inp - cached) * p[0] + cached * p[1] + outp * p[2]) / 1e6

def spent(ledger):
    total = 0.0
    if os.path.exists(ledger):
        for line in open(ledger):
            line = line.strip()
            if line:
                total += json.loads(line).get('cost_usd', 0.0)
    return total

def book(ledger, entry):
    entry['ts'] = time.strftime('%Y-%m-%dT%H:%M:%S')
    entry['spent_after_usd'] = round(spent(ledger) + entry.get('cost_usd', 0.0), 4)
    with open(ledger, 'a') as f:
        f.write(json.dumps(entry) + '\n')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--clip', required=True); ap.add_argument('--prompt', required=True)
    ap.add_argument('--out', required=True); ap.add_argument('--tag', required=True)
    ap.add_argument('--ledger', required=True)
    ap.add_argument('--cap', type=float, default=15.0); ap.add_argument('--reserve', type=float, default=3.0)
    ap.add_argument('--model', default='gpt-6.3-astra')
    ap.add_argument('--key-file', default=os.path.expanduser('~/.config/openai-video-key'))
    ap.add_argument('--max-output', type=int, default=8000)
    ap.add_argument('--yes', action='store_true', help='really upload and ask (costs money)')
    a = ap.parse_args()
    if a.cap > 15.0:
        sys.exit('ask: the cap cannot be raised above $15 here')
    so_far = spent(a.ledger)
    print('ask: spent so far $%.3f of $%.2f; this call reserves $%.2f' % (so_far, a.cap, a.reserve))
    if so_far + a.reserve > a.cap:
        sys.exit('ask: REFUSED, the call could pass the cap')
    if not a.yes:
        print('ask: dry run (no --yes): would upload %s (%d bytes) and ask %s' % (a.clip, os.path.getsize(a.clip), a.model))
        return
    os.makedirs(a.out, exist_ok=True)
    s = requests.Session()
    s.headers['Authorization'] = 'Bearer ' + open(a.key_file).read().strip()
    prompt = open(a.prompt).read()
    base = os.path.join(a.out, a.tag)
    t0 = time.time()
    file_id = None
    try:
        with open(a.clip, 'rb') as f:
            r = s.post(API + '/files', data={'purpose': 'user_data', 'expires_after[anchor]': 'created_at', 'expires_after[seconds]': '3600'},
                       files={'file': ('clip.mp4', f, 'video/mp4')}, timeout=600)
        if r.status_code != 200:
            sys.exit('ask: upload failed: %d %s' % (r.status_code, r.text[:500]))
        file_id = r.json()['id']
        body = {
            'model': a.model, 'store': False, 'max_output_tokens': a.max_output,
            'tools': [{'type': 'video_read', 'execution': 'server'}],
            'input': [{'role': 'user', 'content': [
                {'type': 'input_video_reference', 'execution': 'server', 'file_id': file_id},
                {'type': 'input_text', 'text': prompt}]}],
        }
        sent = False
        try:
            sent = True
            r = s.post(API + '/responses', json=body, timeout=1500)
        except requests.RequestException as e:
            book(a.ledger, {'clip': os.path.basename(a.clip), 'tag': a.tag, 'cost_usd': a.reserve, 'note': 'no reply (%s): booked at the reserve' % type(e).__name__})
            sys.exit('ask: no reply; booked at the reserve')
        if r.status_code != 200:
            # a refused request (4xx) is not billed; a server error after it was accepted may be: book the reserve
            c = a.reserve if r.status_code >= 500 else 0.0
            book(a.ledger, {'clip': os.path.basename(a.clip), 'tag': a.tag, 'cost_usd': c, 'note': 'HTTP %d' % r.status_code})
            open(base + '.error.json', 'w').write(r.text)
            sys.exit('ask: request failed: %d %s' % (r.status_code, r.text[:800]))
        resp = r.json()
        usage = resp.get('usage') or {}
        c = cost_of(usage) if usage else a.reserve
        reads = [o for o in resp.get('output', []) if o.get('type') == 'video_read_call']
        book(a.ledger, {'clip': os.path.basename(a.clip), 'tag': a.tag, 'model': resp.get('model'), 'status': resp.get('status'),
                        'usage': usage, 'cost_usd': round(c, 4), 'video_reads': len(reads), 'seconds': round(time.time() - t0, 1)})
        # the reply without the frames themselves (they would be megabytes of pictures)
        def slim(o):
            if isinstance(o, dict):
                return {k: ('<%d chars>' % len(v) if isinstance(v, str) and len(v) > 4000 and k not in ('text',) else slim(v)) for k, v in o.items()}
            if isinstance(o, list):
                return [slim(x) for x in o]
            return o
        json.dump(slim(resp), open(base + '.response.json', 'w'), indent=1)
        text = resp.get('output_text') or ''.join(c2.get('text', '') for o in resp.get('output', []) if o.get('type') == 'message' for c2 in o.get('content', []) if c2.get('type') == 'output_text')
        open(base + '.answer.txt', 'w').write(text)
        print('ask: %s %s: $%.3f (input %s, cached %s, output %s), %d video reads, %.0f s; spent $%.3f' % (
            os.path.basename(a.clip), a.tag, c, usage.get('input_tokens'), (usage.get('input_tokens_details') or {}).get('cached_tokens'),
            usage.get('output_tokens'), len(reads), time.time() - t0, spent(a.ledger)))
    finally:
        if file_id:
            gone = False
            for _ in range(5):
                d = s.delete(API + '/files/' + file_id, timeout=60)
                g = s.get(API + '/files/' + file_id, timeout=60)
                if g.status_code == 404:
                    gone = True
                    break
                time.sleep(2)
            print('ask: uploaded file deleted and gone: %s' % gone)
            with open(os.path.join(a.out, 'uploads.log'), 'a') as f:
                f.write('%s %s %s deleted_and_gone=%s\n' % (time.strftime('%Y-%m-%dT%H:%M:%S'), a.tag, file_id, gone))
            if not gone:
                sys.exit('ask: WARNING: the uploaded file %s is still there (it expires within the hour)' % file_id)

if __name__ == '__main__':
    main()
