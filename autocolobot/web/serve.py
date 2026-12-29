#!/usr/bin/env python3
"""Serve a staged upload (deploy-thiago-pub.sh --stage DIR) locally the way thiago.pub would.

thiago.pub is CloudFront in front of an S3 static-website endpoint. This server mimics what the page sees:
  - each object is sent byte for byte as staged, with the headers it would be uploaded with
    (DIR/_headers.json: Content-Type, Content-Encoding, Cache-Control);
  - the bucket's index document: /<prefix>/ serves <prefix>/public-resume.html, and /<prefix> (no slash)
    redirects to /<prefix>/ as the S3 website endpoint does (302);
  - anything else is a 404.
It also serves a plain site dir (no _headers.json): types from the extension, no encoding.

  serve.py DIR [--port 8765] [--host 127.0.0.1] [--https CERT KEY] [--index public-resume.html]
           [--log requests.log]

Browsers only offer brotli over HTTPS; --https with a self-signed certificate reproduces that locally.
"""
import argparse
import http.server
import json
import os
import re
import ssl
import sys
import threading
import time
import urllib.parse

TYPES = {'.wasm': 'application/wasm', '.js': 'text/javascript', '.json': 'application/json',
         '.data': 'application/octet-stream', '.html': 'text/html; charset=utf-8', '.png': 'image/png',
         '.jpg': 'image/jpeg', '.mp4': 'video/mp4', '.ogg': 'audio/ogg'}


def make_handler(root, index, log):
    lock = threading.Lock()
    cache = {'mtime': None, 'headers': {}}

    def headers_now():
        # DIR/_headers.json, re-read when it changes (a re-staged upload needs no restart).
        hp = os.path.join(root, '_headers.json')
        try:
            m = os.path.getmtime(hp)
        except OSError:
            return {}
        if m != cache['mtime']:
            cache['headers'], cache['mtime'] = json.load(open(hp)), m
        return cache['headers']

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.1'

        def log_message(self, fmt, *args):
            pass

        def _record(self, status, key, sent):
            if log:
                with lock:
                    log.write('%s %s %s %d key=%s sent=%d accept-encoding=%r encoding=%s\n' % (
                        time.strftime('%H:%M:%S'), self.command, self.path, status, key, sent,
                        self.headers.get('Accept-Encoding'), (headers_now().get(key) or {}).get('Content-Encoding', '-')))
                    log.flush()

        def _send(self, status, body=b'', extra=None):
            self.send_response(status)
            for k, v in (extra or {}).items():
                self.send_header(k, v)
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            if self.command != 'HEAD':
                self.wfile.write(body)

        def do_GET(self):
            path = urllib.parse.unquote(urllib.parse.urlsplit(self.path).path)
            key = path.lstrip('/')
            if '..' in key.split('/'):
                return self._send(400)
            if key == '' or key.endswith('/'):
                key += index
            file = os.path.join(root, key)
            if not os.path.isfile(file):
                if os.path.isfile(os.path.join(root, key, index)):     # S3 website: /dir -> /dir/
                    self._record(302, key, 0)
                    return self._send(302, extra={'Location': path + '/'})
                self._record(404, key, 0)
                return self._send(404, b'404 Not Found: ' + key.encode(), {'Content-Type': 'text/plain'})
            body = open(file, 'rb').read()
            h = dict(headers_now().get(key) or {})
            h.setdefault('Content-Type', TYPES.get(os.path.splitext(key)[1], 'application/octet-stream'))
            # A byte range (a video player asks for them; S3 and CloudFront answer them): bytes=a-b, a-, -n.
            h['Accept-Ranges'] = 'bytes'
            m = re.fullmatch(r'bytes=(\d*)-(\d*)', self.headers.get('Range') or '')
            if m and (m.group(1) or m.group(2)):
                n = len(body)
                lo = int(m.group(1)) if m.group(1) else max(0, n - int(m.group(2)))
                hi = min(int(m.group(2)), n - 1) if m.group(1) and m.group(2) else n - 1
                if lo > hi or lo >= n:
                    self._record(416, key, 0)
                    return self._send(416, extra={'Content-Range': 'bytes */%d' % n})
                h['Content-Range'] = 'bytes %d-%d/%d' % (lo, hi, n)
                self._record(206, key, hi - lo + 1)
                return self._send(206, body[lo:hi + 1], h)
            self._record(200, key, len(body))
            self._send(200, body, h)

        do_HEAD = do_GET

    return Handler


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('root')
    ap.add_argument('--port', type=int, default=8765)
    ap.add_argument('--host', default='127.0.0.1')
    ap.add_argument('--https', nargs=2, metavar=('CERT', 'KEY'))
    ap.add_argument('--index', default='public-resume.html')
    ap.add_argument('--log')
    a = ap.parse_args()
    log = open(a.log, 'a') if a.log else None
    srv = http.server.ThreadingHTTPServer((a.host, a.port), make_handler(a.root, a.index, log))
    scheme = 'http'
    if a.https:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(a.https[0], a.https[1])
        srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
        scheme = 'https'
    print('serving %s on %s://%s:%d/' % (a.root, scheme, a.host, a.port), flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    sys.exit(main())
