#!/usr/bin/env node
// Does the page get through a broken connection (index.html: netFetch)? A server of its own hands out a built site
// and cuts, stalls or refuses the files on purpose; a headless browser on the GPU loads the page each time and must
// end in a running game, with the same first simulation steps as the uncut run (the duel: ?dettrace=1).
//
//   node netcut.mjs --site <built dir> --out <dir> --playwright <dir with playwright-core>
//                   [--browser chrome|firefox] [--phone 1] [--cases a,b,..] [--page duel|play|battle|live]
//                   [--serve s3|ranges|plain] [--kbps 0] [--chrome <binary>] [--steps 400] [--steps-wait 40]
//                   (--page battle --steps 67638 --steps-wait 300: the whole battle of seed 1001, README's sum)
//                   [--h2 1]   the server speaks HTTP/2 over TLS (a certificate of its own, made with openssl), as
//                              thiago.pub does. Chrome ends the running downloads of an HTTP/2 connection when
//                              the network changes (ERR_NETWORK_CHANGED), not those of HTTP/1.1: netchange needs it.
//                   [--server-only 1 --listen <ip> --port <n> --for <s>]   the server alone (slowed with --kbps)
//                   [--base <url>]    no server of its own: the pages of one started with --server-only elsewhere
//                                     (outside the browser's network namespace: the netchange and linkdown cases
//                                     then go through the namespace's interface, as a visitor's do; no cut rules)
//
// --serve s3      every file gzip-encoded, ranges answered in encoded bytes (what thiago.pub does with brotli): the
//                 page cannot go on from the middle, it starts the file again and skips what it has.
//         ranges  files as they are, Accept-Ranges + ETag: the page asks for the rest only (Range + If-Range).
//         plain   files as they are, no ranges (web/serve.py on the LAN).
// Cases (default: all that fit the page):
//   base      nothing cut: the reference steps
//   route0    the browser's own abort of the first request for each start-up file (Playwright route, at 0 %)
//   cut0      the server drops the connection before the headers, engine and data pack
//   mid       the engine cut at 40 %, the data pack at 50 %
//   twice     both cut twice in a row (30 % and 60 %)
//   scripts   the pack loader and the engine's script: one refused, one cut in the middle; a variant's file cut
//   offline   the browser offline for 10 s in the middle of the (slowed) download: its switch (navigator.onLine, the
//             events, new requests refused) and, as that leaves running downloads alone, their connections closed
//   stall     the data pack stops coming in the middle, the connection stays open (the page's 30 s rule)
//   giveup    the data pack cut on every try: "Try again" appears after the last one; the cut ends, a click, it runs
//   e404      the engine answers 404: the error and the button at once, no second request
//   sound     the sound pack and the music refused for good (?sound=1): the game runs, silent
//   static    the page's own acsound.js refused once: fetched again, the page starts anew with sound
//   netchange (inside a network namespace only: tools/livecheck/netns node netcut.mjs ...) a real change of network in
//             the middle of the (slowed) download: an interface with an address appears, 3 s later it is gone again.
//             This is what a USB adapter did on 2026-12-25 (Chrome: ERR_NETWORK_CHANGED on every running download).
//   linkdown  (namespace only) the namespace's one interface down for 10 s, then up again
//   frame     (--page live) the live page itself: its table's script and the stage's page refused once each (the
//             browser's abort): the script is asked for again, the frame is loaded again, the match runs
// Out: netcut.json, one line per case; exit 1 if a case failed.
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import http2 from 'node:http2';
import path from 'node:path';
import zlib from 'node:zlib';
import { execSync } from 'node:child_process';
import { createRequire } from 'node:module';

const args = {};
for (let i = 2; i < process.argv.length; i++) { const k = process.argv[i].replace(/^--/, ''); args[k] = process.argv[++i]; }
if (!args.site || !args.out || !args.playwright) { console.error('usage: netcut.mjs --site <dir> --out <dir> --playwright <dir> [options] (see the head of the file)'); process.exit(2); }
const site = path.resolve(args.site), out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const kind = args.page || 'duel', mode = args.serve || 's3', browserName = args.browser || 'chrome';
const STEPS = Number(args.steps || 400);
const manifest = JSON.parse(fs.readFileSync(path.join(site, kind === 'live' ? 'stage.json' : 'site.json'), 'utf8'));
const F = manifest.files, WASM = F['colobot.wasm'], DATA = F['colobot.data'], JS = F['colobot.js'], DJS = F['colobot-data.js'];

// ---- the server -------------------------------------------------------------------------------------------------
const TYPES = { '.wasm': 'application/wasm', '.js': 'text/javascript', '.json': 'application/json', '.html': 'text/html; charset=utf-8', '.data': 'application/octet-stream', '.ogg': 'audio/ogg', '.jpg': 'image/jpeg' };
const cache = new Map();
function object(file) {
  if (!cache.has(file)) {
    const raw = fs.readFileSync(file);
    cache.set(file, { raw, body: mode === 's3' ? zlib.gzipSync(raw, { level: 1 }) : raw, etag: '"' + crypto.createHash('md5').update(raw).digest('hex') + '"' });
  }
  return cache.get(file);
}
// rules: { match: <substring of the path>, times: <n requests it still applies to>, at: <fraction of the answer's
// bytes, 0 = before the headers>, how: 'cut' | 'stall' | 404 }; a rule's turns are used up in order.
let rules = [], kbps = Number(args.kbps || 0), hits = [];
const open = new Set();
let tls = null;
if (args.h2 === '1') {
  const k = path.join(out, 'netcut-key.pem'), c = path.join(out, 'netcut-cert.pem');
  execSync('openssl req -x509 -newkey rsa:2048 -nodes -keyout ' + JSON.stringify(k) + ' -out ' + JSON.stringify(c) + ' -days 2 -subj /CN=127.0.0.1 -addext subjectAltName=IP:127.0.0.1 2>/dev/null');
  tls = { key: fs.readFileSync(k), cert: fs.readFileSync(c), allowHTTP1: true };
  fs.unlinkSync(k);
}
const server = (tls ? http2.createSecureServer.bind(http2, tls) : http.createServer)(function (req, res) {
  const p = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  let file = path.join(site, p.endsWith('/') ? p + 'index.html' : p);
  if (!file.startsWith(site) || !fs.existsSync(file) || !fs.statSync(file).isFile()) { res.writeHead(404, { 'Content-Length': 0 }); return res.end(); }
  const hit = { path: p, range: req.headers.range || null, sent: 0, status: 0, rule: null };
  hits.push(hit);
  const rule = rules.find((r) => r.times > 0 && p.includes(r.match));
  if (rule) { rule.times--; hit.rule = rule.how + '@' + rule.at; }
  if (rule && rule.how === 404) { hit.status = 404; res.writeHead(404, { 'Content-Length': 0 }); return res.end(); }
  if (rule && rule.how === 'cut' && rule.at === 0) { hit.status = -1; return req.socket.destroy(); }
  const o = object(file);
  const h = { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' };
  if (mode === 's3') h['Content-Encoding'] = 'gzip';
  if (mode !== 'plain') { h['Accept-Ranges'] = 'bytes'; h.ETag = o.etag; }
  let from = 0, status = 200;
  const m = /^bytes=(\d+)-$/.exec(req.headers.range || '');
  if (m && mode !== 'plain' && (!req.headers['if-range'] || req.headers['if-range'] === o.etag) && Number(m[1]) < o.body.length) {
    from = Number(m[1]); status = 206; h['Content-Range'] = 'bytes ' + from + '-' + (o.body.length - 1) + '/' + o.body.length;
  }
  const part = o.body.subarray(from);
  h['Content-Length'] = part.length;
  hit.status = status;
  res.writeHead(status, h);
  const stopAt = rule ? Math.max(1, Math.floor(part.length * rule.at)) : part.length;
  const chunk = kbps ? Math.max(1024, Math.round(kbps * 1000 / 8 / 20)) : 256 * 1024;
  let at = 0;
  (function send() {
    if ((res.stream || res).destroyed) return;
    if (at >= stopAt) {
      if (!rule) return res.end();
      if (rule.how === 'cut') return res.destroy();
      return;                                           // stall: nothing more, the connection stays
    }
    const n = Math.min(chunk, stopAt - at);
    hit.sent += n;
    const more = res.write(part.subarray(at, at + n));
    at += n;
    if (kbps) setTimeout(send, 50); else if (more) setImmediate(send); else res.once('drain', send);
  })();
});
server.on('connection', (s) => { open.add(s); s.on('close', () => open.delete(s)); });
if (!args.base) await new Promise((r) => server.listen(Number(args.port || 0), args.listen || '127.0.0.1', r));
const base = args.base || (tls ? 'https://' : 'http://') + (args.listen || '127.0.0.1') + ':' + server.address().port + '/';
if (args['server-only']) {
  console.log('netcut: serving ' + site + ' at ' + base + ' (' + mode + (kbps ? ', ' + kbps + ' kbit/s' : '') + ') for ' + (args.for || 600) + ' s');
  await sleep(Number(args.for || 600) * 1000);
  process.exit(0);
}

// ---- the browser ------------------------------------------------------------------------------------------------
const require = createRequire(path.resolve(args.playwright) + '/x.js');
const pw = require('playwright-core');
const chromePath = args.chrome || (function () {
  const d = path.join(process.env.HOME, '.cache/puppeteer/chrome');
  const v = fs.readdirSync(d).sort().pop();
  return path.join(d, v, 'chrome-linux64/chrome');
})();
const browser = browserName === 'firefox'
  ? await pw.firefox.launch({ headless: true, firefoxUserPrefs: { 'webgl.force-enabled': true, 'layers.acceleration.force-enabled': true, 'gfx.webrender.all': true } })
  : await pw.chromium.launch({ executablePath: chromePath, headless: true, args: ['--no-sandbox', '--headless=new', '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=' + (args.angle || 'gl-egl'), '--autoplay-policy=no-user-gesture-required'] });
const phone = args.phone === '1';

const startUp = [WASM, DATA, JS, DJS];
const CASES = {
  base: {},
  route0: { route: startUp, expect: { interruptions: 2 } },
  cut0: { rules: [{ match: WASM, times: 1, at: 0, how: 'cut' }, { match: DATA, times: 1, at: 0, how: 'cut' }], expect: {} },   // (browsers repeat by themselves a request whose kept connection was closed: Chrome one of the two, Firefox both; the page may see none)
  mid: { rules: [{ match: WASM, times: 1, at: 0.4, how: 'cut' }, { match: DATA, times: 1, at: 0.5, how: 'cut' }], expect: { interruptions: 2, said: true } },
  twice: { rules: [{ match: WASM, times: 2, at: 0.3, how: 'cut' }, { match: DATA, times: 2, at: 0.3, how: 'cut' }], expect: { interruptions: 4, said: true } },
  scripts: { rules: [{ match: DJS, times: 1, at: 0, how: 'cut' }, { match: JS, times: 1, at: 0.5, how: 'cut' }, { match: 'variants/', times: 1, at: 0.5, how: 'cut' }],
             query: kind === 'duel' ? 'variant=quick-B1' : '', expect: { scripts: 2, interruptions: 1 }, ownSteps: kind === 'duel' },   // (the one refused before its headers is repeated by the browser itself)
  offline: { kbps: 4000, offline: [0.25, 10000], expect: { interruptions: 1, said: true, offline: true } },
  stall: { rules: [{ match: DATA, times: 1, at: 0.5, how: 'stall' }], expect: { interruptions: 1, said: true }, timeout: 120000 },
  giveup: { rules: [{ match: DATA, times: 1000, at: 0.2, how: 'cut' }], giveup: true, expect: { interruptions: 6, said: true }, timeout: 150000 },
  e404: { rules: [{ match: WASM, times: 1000, at: 0, how: 404 }], fails: true },
  sound: { rules: [{ match: 'sounds.', times: 1000, at: 0, how: 'cut' }, { match: 'music-', times: 1000, at: 0, how: 'cut' }], query: 'sound=1', sound: true, timeout: 120000 },
  static: { route: ['acsound.'], query: 'sound=1', expect: { reloaded: true } },
  netchange: { kbps: Number(args.kbps || 4000), ns: [0.25, 'ip link add acdummy type dummy && ip addr add 10.99.0.1/24 dev acdummy && ip link set acdummy up', 3000, 'ip link del acdummy'], expect: { interruptions: browserName === 'firefox' ? 0 : 1 } },
  linkdown: { kbps: Number(args.kbps || 4000), ns: [0.25, 'ip link set tap0 down', 10000, 'ip link set tap0 up; ip route add default via 10.0.2.2'], expect: {} },
  frame: { route: ['live-schedule.', 'stage.html'], livePage: true },
};
const want = (args.cases || Object.keys(CASES).join(',')).split(',').filter((c) => CASES[c]);
const results = [];
let refSteps = null, failed = 0;

async function runCase(name) {
  const c = CASES[name];
  rules = (c.rules || []).map((r) => Object.assign({}, r)); hits = []; kbps = c.kbps || Number(args.kbps || 0);
  const ctx = await browser.newContext(phone
    ? { ignoreHTTPSErrors: true, viewport: { width: 412, height: 915 }, deviceScaleFactor: browserName === 'firefox' ? 1 : 2.625, hasTouch: true, ...(browserName === 'firefox' ? {} : { isMobile: true }) }
    : { ignoreHTTPSErrors: true, viewport: { width: 1280, height: 720 } });
  const page = await ctx.newPage();
  const errs = [], steps = [], said = new Set(), nsLog = [], codes = new Set();
  let loads = 0;
  page.on('console', (m) => {
    const t = m.text();
    const d = /ACDET (.*?)( parts=.*)?$/.exec(t);
    if (d) { if (steps.length < STEPS) steps.push(d[1]); return; }
    if (m.type() === 'error') { errs.push(t.slice(0, 160)); const k = /ERR_[A-Z_0-9]+|NS_ERROR_[A-Z_]+/.exec(t); if (k) codes.add(k[0]); }
  });
  page.on('pageerror', (e) => errs.push('pageerror: ' + String(e).slice(0, 160)));
  page.on('load', () => { loads++; });
  const routed = new Set();
  if (c.route) await page.route('**/*', (route) => {
    const u = route.request().url();
    const hit = c.route.find((f) => u.includes(f));
    if (hit && !routed.has(hit)) { routed.add(hit); return route.abort('internetdisconnected'); }
    return route.continue();
  });
  const q = ['dettrace=1', 'seed=1001'].concat(kind === 'duel' || kind === 'battle' ? ['intro=0'] : [], c.query ? [c.query] : []).join('&');
  const url = base + (kind === 'live' ? 'stage.html' : '') + '?' + q + (kind === 'live' ? '&variant=' + (manifest.variants ? manifest.variants.default : '') : '');
  const read = () => page.evaluate(() => window.acweb ? {
    state: acweb.state, level: !!acweb.levelLoaded, loaded: acweb.loaded, net: acweb.net && { state: acweb.net.state, interruptions: acweb.net.interruptions, resumed: acweb.net.resumed, restarted: acweb.net.restarted, log: acweb.net.log },
    sub: document.querySelector('#loading .sub').textContent, msg: document.querySelector('#loading .msg').textContent,
    button: !!(document.getElementById('loadRetry') && document.getElementById('loadRetry').style.display !== 'none' && document.getElementById('loading').classList.contains('shown')),
    sound: acweb.sound && { state: acweb.sound.state, music: acweb.sound.music }, onLine: navigator.onLine,
  } : null).catch(() => null);
  const t0 = Date.now();
  await page.goto(url, { waitUntil: 'commit', timeout: 30000 }).catch((e) => errs.push('goto: ' + String(e).slice(0, 120)));
  const needLevel = kind !== 'play';
  let st = null, wentOffline = false, clicked = false, sawButton = false, failedSeen = null, offAt = null, onAt = null;
  const limit = c.timeout || 90000;
  while (Date.now() - t0 < limit) {
    st = await read();
    if (st) {
      if (/interrupted|No connection|Connection lost/.test(st.sub + st.msg)) said.add((st.msg + ' / ' + st.sub).slice(0, 90));
      if (st.button) sawButton = true;
      if (c.offline && !wentOffline && st.loaded >= c.offline[0]) {
        wentOffline = true;
        await ctx.setOffline(true);
        for (const s of open) s.destroy();
        offAt = Date.now() - t0;
        setTimeout(() => { onAt = Date.now() - t0; ctx.setOffline(false).catch(() => {}); }, c.offline[1]);
      }
      if (c.ns && !wentOffline && st.loaded >= c.ns[0]) {
        wentOffline = true; offAt = Date.now() - t0;
        nsLog.push(String(execSync('(' + c.ns[1] + ') 2>&1; ip -br addr | tr -s " " | tr "\n" ";"', { shell: '/bin/sh' })).trim());
        setTimeout(() => { onAt = Date.now() - t0; nsLog.push(String(execSync('(' + c.ns[3] + ') 2>&1; ip -br addr | tr -s " " | tr "\n" ";"', { shell: '/bin/sh' })).trim()); }, c.ns[2]);
      }
      if (c.giveup && st.button && st.net.state === 'failed' && !clicked) {
        clicked = true; failedSeen = { msg: st.msg, sub: st.sub, t: Date.now() - t0 };
        rules = [];                                    // the connection is back
        await page.screenshot({ path: path.join(out, name + '-failed.png') });
        if (phone) await page.tap('#loadRetry'); else await page.click('#loadRetry');
      }
      if (st.state === 'running' && (st.level || !needLevel)) break;
      if (st.state === 'aborted') break;
    }
    await sleep(100);
  }
  const secs = Math.round((Date.now() - t0) / 100) / 10;
  const running = !!st && st.state === 'running' && (st.level || !needLevel);
  // the first simulation steps, and the sound's fate
  if (running && kind !== 'play') { const t1 = Date.now(); while (steps.length < STEPS && Date.now() - t1 < Number(args['steps-wait'] || 40) * 1000) await sleep(200); }
  if (running && c.sound) { await page.mouse.click(200, 200).catch(() => {}); const t1 = Date.now(); while (Date.now() - t1 < 45000) { st = await read(); if (st && st.sound && st.sound.state === 'error') break; await sleep(500); } }
  const after = await read();
  await page.screenshot({ path: path.join(out, name + '.png') }).catch(() => {});
  // (the sum of README's reference traces: md5 over the "ACDET ..." lines without their particle part, 12 digits)
  const sum = steps.length ? crypto.createHash('md5').update(steps.map((l) => 'ACDET ' + l + '\n').join('')).digest('hex').slice(0, 12) : null;
  const per = (f) => hits.filter((h) => f && h.path.includes(f));
  const bytes = (f) => per(f).reduce((a, h) => a + h.sent, 0);
  const r = {
    case: name, page: kind, serve: mode + (tls ? ' h2' : ''), browser: browserName + (phone ? ' phone' : ''), running, secs, state: st && st.state,
    interruptions: st && st.net ? st.net.interruptions : null, resumed: st && st.net ? st.net.resumed : null, restarted: st && st.net ? st.net.restarted : null,
    said: Array.from(said), codes: Array.from(codes), nsLog, onLine: after && after.onLine, button: sawButton, failedSeen, loads, offAt, onAt,
    requests: { wasm: per(WASM).length, data: per(DATA).length, js: per(JS).length, djs: per(DJS).length },
    sentOverSize: { wasm: Math.round(100 * bytes(WASM) / object(path.join(site, WASM)).body.length) / 100, data: Math.round(100 * bytes(DATA) / object(path.join(site, DATA)).body.length) / 100 },
    ranges: hits.filter((h) => h.status === 206).length,
    steps: steps.length, sum, sound: after && after.sound, errors: errs.filter((e) => !/Failed to load resource|ERR_|NetworkError|ACSND/.test(e)).slice(0, 4), netErrors: errs.filter((e) => /Failed to load resource|ERR_|NetworkError/.test(e)).length,
    why: [],
  };
  const e = c.expect || {};
  if (c.fails) {
    if (r.state !== 'aborted') r.why.push('expected the error screen, state ' + r.state);
    if (!sawButton) r.why.push('no Try again button');
    if (r.requests.wasm !== 1) r.why.push('the 404 was asked for ' + r.requests.wasm + ' times');
    r.msg = st && (st.msg + ' / ' + st.sub);
  } else {
    if (!running) r.why.push('not running after ' + secs + ' s: ' + (st ? st.state + ', ' + st.msg + ' / ' + st.sub : 'no page'));
    if (e.interruptions && !(r.interruptions >= e.interruptions)) r.why.push('interruptions ' + r.interruptions + ' < ' + e.interruptions);
    if (e.said && !said.size) r.why.push('the overlay never said so');
    if (e.scripts && (r.requests.js < e.scripts || r.requests.djs < e.scripts)) r.why.push('the scripts were not asked for again');
    if (e.offline && !Array.from(said).some((t) => /No connection/.test(t))) r.why.push('the overlay never said "No connection"');
    if (e.offline && !(onAt && secs * 1000 > onAt)) r.why.push('running before the connection was back');
    if (c.giveup && !failedSeen) r.why.push('no Try again button after the last try');
    if (e.reloaded && loads < 2) r.why.push('the page did not start anew');
    if (e.reloaded && !(after && after.sound && after.sound.state !== 'none')) r.why.push('no sound after the new start');
    if (c.sound && !(after && after.sound && after.sound.state === 'error')) r.why.push('sound state ' + JSON.stringify(after && after.sound) + ', expected error');
    if (r.errors.length) r.why.push('console: ' + r.errors[0]);
    if (running && kind !== 'play' && !c.ownSteps) {
      if (name === 'base') refSteps = sum;
      else if (refSteps && sum !== refSteps) r.why.push('the first ' + STEPS + ' steps differ from the uncut run (' + sum + ' v ' + refSteps + ')');
      if (steps.length < STEPS) r.why.push('only ' + steps.length + ' steps');
    }
    // with ranges only the rest is sent again (what the server had written into a connection that was then closed
    // is counted as sent: a few hundred KB per cut)
    if (r.requests.wasm + r.requests.data > 2 && mode === 'ranges' && !c.giveup && r.sentOverSize.data > 1.25) r.why.push('data bytes sent ' + r.sentOverSize.data + ' x its size with ranges');
  }
  r.pass = r.why.length === 0;
  if (!r.pass) failed++;
  results.push(r);
  console.log(JSON.stringify(r));
  await ctx.close();
  for (const s of open) s.destroy();
}

// The live page (index.html?match=1: that match, starting 12 s from now) with its script and its stage's page
// refused once: the stage in the frame must come up and run.
async function runFrame(name) {
  const c = CASES[name];
  rules = []; hits = []; kbps = 0;
  const ctx = await browser.newContext({ viewport: phone ? { width: 412, height: 915 } : { width: 1280, height: 720 } });
  const page = await ctx.newPage();
  const errs = [], routed = new Set();
  page.on('pageerror', (e) => errs.push('pageerror: ' + String(e).slice(0, 160)));
  await page.route('**/*', (route) => {
    const u = route.request().url();
    const hit = c.route.find((f) => u.includes(f));
    if (hit && !routed.has(hit)) { routed.add(hit); return route.abort('internetdisconnected'); }
    return route.continue();
  });
  const t0 = Date.now();
  await page.goto(base + 'index.html?match=1', { waitUntil: 'commit', timeout: 30000 }).catch((e) => errs.push('goto: ' + String(e).slice(0, 120)));
  let st = null;
  while (Date.now() - t0 < 90000) {
    st = await page.evaluate(() => {
      const f = document.querySelector('#frameBox iframe');
      let a = null; try { a = f && f.contentWindow && f.contentWindow.acweb; } catch (e) { a = null; }
      return { live: !!window.aclive, frames: window.aclive && aclive.frames, frameRetries: window.aclive && aclive.frameRetries || 0, stage: a ? a.state : null, level: !!(a && a.levelLoaded), t: a && a.live ? a.live.state : null };
    }).catch(() => null);
    if (st && st.stage === 'running' && st.level) break;
    await sleep(200);
  }
  await page.screenshot({ path: path.join(out, name + '.png') }).catch(() => {});
  const r = { case: name, page: kind, serve: mode, browser: browserName + (phone ? ' phone' : ''), secs: Math.round((Date.now() - t0) / 100) / 10, refused: Array.from(routed), state: st, errors: errs.slice(0, 4), why: [] };
  r.running = !!st && st.stage === 'running' && st.level;
  if (!r.running) r.why.push('the stage is not running: ' + JSON.stringify(st));
  if (routed.size < c.route.length) r.why.push('not every file was refused: ' + r.refused.join(', '));
  if (st && !st.frameRetries) r.why.push('the frame was not loaded again');
  if (errs.length) r.why.push(errs[0]);
  r.pass = r.why.length === 0;
  if (!r.pass) failed++;
  results.push(r);
  console.log(JSON.stringify(r));
  await ctx.close();
  for (const s of open) s.destroy();
}

for (const name of want) {
  if ((name === 'sound' || name === 'static') && !manifest.sound) continue;
  if (CASES[name].ns && !(fs.existsSync('/sys/class/net/tap0') && process.getuid() === 0)) continue;
  if (CASES[name].livePage) { if (kind === 'live') await runFrame(name); continue; }
  await runCase(name);
}
fs.writeFileSync(path.join(out, 'netcut.json'), JSON.stringify({ site, page: kind, serve: mode, browser: browserName, phone, results }, null, 1));
console.log('netcut: ' + (results.length - failed) + ' of ' + results.length + ' passed (' + kind + ', ' + mode + ', ' + browserName + (phone ? ' phone' : '') + ')');
await browser.close();
if (!args.base) server.close();
process.exit(failed ? 1 : 0);
