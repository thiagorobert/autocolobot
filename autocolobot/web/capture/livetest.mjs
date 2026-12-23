#!/usr/bin/env node
// The live page (web/live/live.html) in headless Chrome on the GPU: is it one channel for everybody, and does a
// phone-sized window get through a match, the intermission and the next start.
//
//   node livetest.mjs --site <built live dir> --out <dir> --mode sync|run|join [--at <n>:<s>] [--mobile WxH@DPR]
//                     [--desktop WxH] [--gap 20] [--query 'k=v&..'] [--chrome <binary>] [--angle gl-egl]
//
// --at <n>:<s>   where on the channel the (first) window opens: s seconds after match n's start (negative: before it,
//                in its intermission). The page's ?shift= puts its clock there; every window of a run gets the same
//                shift, so they are on one clock, as real visitors are.
// --mode sync    two Chrome processes, the second started --gap s after the first, both mid-match (?catchup=600: join
//                whatever the fast-forward costs). Checks: the same match number; the game time on both at the same
//                moment, five readings, within 1 game-s; both frozen on the same simulation step a few seconds on
//                (the capture's freeze hook): every object's place and shield, a checksum of them, equal; then on to
//                the end: the referee's line equal on both and equal to the table's (the instrument's).
// --mode run     one window from --at (default: 8 s before the match) through the match, its result, the intermission
//                and 6 s of the next match. Checks: a side is picked by a tap and the result says whether it was
//                called, the tally counts it; the score strip, the card and the pick bar lie inside the picture; the
//                next match's stage is another frame and goes live on time; nothing unknown on the console.
// --mode join    one window opened mid-match with the page's own rule (?catchup= default): reports what it chose
//                (join or wait), the estimate, and, joined, the fast-forward's time and rate.
// --mode match   the featured duel's link, ?match=<n> (n from --at): that match from its start whatever the clock says,
//                with the "not the live channel" banner, to its result (the table's line) and the buttons after it.
// Out: NN-<name>.png, livetest.json, console-<w>.log. Exit 1 if a check failed.
import { spawn } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { createRequire } from 'node:module';

const args = {};
for (let i = 2; i < process.argv.length; i++) { const k = process.argv[i].replace(/^--/, ''); args[k] = process.argv[++i]; }
if (!args.site || !args.out || !['sync', 'run', 'join', 'match'].includes(args.mode)) { console.error('usage: livetest.mjs --site <dir> --out <dir> --mode sync|run|join [options] (see the header)'); process.exit(2); }
const site = path.resolve(args.site), out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const desk = /^(\d+)x(\d+)$/.exec(args.desktop || (args.mobile ? '' : '1280x720'));
const mob = /^(\d+)x(\d+)@([\d.]+)$/.exec(args.mobile || '');
const W = Number((desk || mob)[1]), H = Number((desk || mob)[2]), DPR = mob ? Number(mob[3]) : 1;

// the schedule, as the page computes it
const require = createRequire(import.meta.url);
const jsName = fs.readdirSync(site).find((f) => /^live-schedule\..*js$/.test(f));
const manifest = JSON.parse(/window\.ACLIVE = (\{.*?\});\s*<\/script>/s.exec(fs.readFileSync(path.join(site, 'index.html'), 'utf8'))[1]);
const tmpJs = path.join(os.tmpdir(), 'livetest-schedule-' + process.pid + '.cjs');
fs.copyFileSync(path.join(site, jsName), tmpJs);
const sched = require(tmpJs).create(manifest.schedule);
fs.rmSync(tmpJs);

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.jpg': 'image/jpeg', '.ogg': 'audio/ogg' };
const requests = [];
const server = http.createServer((req, res) => {
  let rel = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (rel.endsWith('/')) rel += 'index.html';
  requests.push(rel);
  const file = path.join(site, path.normalize(rel));
  if (!file.startsWith(site)) { res.writeHead(403).end(); return; }
  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404).end('not found'); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': /\.[0-9a-f]{12}\./.test(rel) ? 'max-age=31536000, immutable' : 'no-cache' });
    res.end(buf);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const base = 'http://127.0.0.1:' + server.address().port + '/';

const findChrome = () => {
  if (args.chrome || process.env.CHROME) return args.chrome || process.env.CHROME;
  const b = path.join(os.homedir(), '.cache/puppeteer/chrome');
  for (const v of (fs.existsSync(b) ? fs.readdirSync(b).sort() : []).reverse()) {
    const p = path.join(b, v, 'chrome-linux64/chrome');
    if (fs.existsSync(p)) return p;
  }
  throw new Error('no Chrome found: pass --chrome');
};
const wins = [];
let finished = false;
function cleanup() {
  if (finished) return;
  finished = true;
  for (const w of wins) { try { w.chrome.kill('SIGKILL'); } catch (e) { /* gone */ } try { fs.rmSync(w.profile, { recursive: true, force: true }); } catch (e) { /* ignore */ } }
  server.close();
}
process.on('exit', cleanup);
process.on('SIGINT', () => { cleanup(); process.exit(130); });
process.on('SIGTERM', () => { cleanup(); process.exit(143); });

// One Chrome process with one page. FRAME = the stage's window inside the live page.
const FRAME = '(document.querySelector("#frameBox iframe") || {}).contentWindow';
async function openWindow(name, url) {
  const angle = args.angle || 'gl-egl';
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'aclive-'));
  const chrome = spawn(findChrome(), [...(process.env.CHROME_SANDBOX === '1' ? [] : ['--no-sandbox']), '--headless=new', '--remote-debugging-port=0',
    '--user-data-dir=' + profile, '--no-first-run', '--window-size=' + W + ',' + H, '--hide-scrollbars', '--mute-audio',
    '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=' + angle, ...(angle === 'swiftshader' ? ['--enable-unsafe-swiftshader'] : ['--use-gl=angle']),
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  const w = { name, chrome, profile, console: [], log: fs.createWriteStream(path.join(out, 'console-' + name + '.log')) };
  wins.push(w);
  const wsUrl = await new Promise((resolve, reject) => {
    let buf = '';
    chrome.stderr.on('data', (d) => { buf += d; const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf); if (m) resolve(m[1]); });
    setTimeout(() => reject(new Error('Chrome did not start: ' + buf.slice(-300))), 30000);
  });
  const ws = new WebSocket(wsUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = () => j(new Error('DevTools socket failed')); });
  let nextId = 1;
  const pending = new Map();
  const note = (level, text) => { w.log.write('[' + level + '] ' + text + '\n'); if (level === 'error' || level === 'warning' || level === 'exception') w.console.push(level + ': ' + text.slice(0, 300)); };
  ws.onmessage = (e) => {
    const msg = JSON.parse(e.data);
    if (msg.id && pending.has(msg.id)) { const p = pending.get(msg.id); pending.delete(msg.id); if (msg.error) p.reject(new Error(msg.error.message)); else p.resolve(msg.result); }
    else if (msg.method === 'Runtime.consoleAPICalled') note(msg.params.type, msg.params.args.map((a) => (a.value !== undefined ? String(a.value) : a.description || '')).join(' '));
    else if (msg.method === 'Runtime.exceptionThrown') note('exception', JSON.stringify(msg.params.exceptionDetails).slice(0, 600));
    else if (msg.method === 'Log.entryAdded') note(msg.params.entry.level, msg.params.entry.text + ' ' + (msg.params.entry.url || ''));
  };
  const send = (method, params = {}, sessionId) => new Promise((resolve, reject) => { const id = nextId++; pending.set(id, { resolve, reject }); ws.send(JSON.stringify({ id, method, params, sessionId })); });
  const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  // the stage's frame is the same process (same origin): its console arrives on this session too
  w.cdp = (method, params) => send(method, params, sessionId);
  await w.cdp('Page.enable'); await w.cdp('Runtime.enable'); await w.cdp('Log.enable');
  await w.cdp('Emulation.setDeviceMetricsOverride', desk ? { width: W, height: H, deviceScaleFactor: 1, mobile: false } : { width: W, height: H, deviceScaleFactor: DPR, mobile: true,
    screenOrientation: W > H ? { type: 'landscapePrimary', angle: 90 } : { type: 'portraitPrimary', angle: 0 } });
  if (!desk) {
    await w.cdp('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
    await w.cdp('Emulation.setUserAgentOverride', { userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36',
      platform: 'Linux armv81', userAgentMetadata: { platform: 'Android', platformVersion: '14', architecture: '', model: 'Pixel 8a', mobile: true } });
  }
  w.ev = async (expression) => {
    const r = await w.cdp('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (r.exceptionDetails) throw new Error(name + ' page: ' + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
    return r.result.value;
  };
  // what the live page and its stage say, in one reading
  w.read = () => w.ev(`(function () { const f = ${FRAME}, a = f && f.acweb, L = a && a.live, v = window.aclive || {};
    return JSON.stringify({ wall: Date.now(), n: v.n, phase: v.phase, joined: v.joined, waiting: v.waiting, result: v.result, mismatch: v.mismatch, estimate: v.estimate,
      frames: v.frames, stage: L ? L.state : null, gameT: L ? L.gameT : null, target: L ? L.target : null, lag: L ? L.lag : null, rate: L ? L.rate : null,
      seekMs: L ? L.seekMs : null, seeks: L ? L.seeks : null, line: L ? L.line : null, stats: L ? L.stats : null, rung: a ? a.rung : null, size: a ? a.size : null,
      preset: a ? a.preset : null, renderer: a ? a.renderer : null, state: a ? a.state : null, times: a ? a.times : null, sound: a && a.sound ? a.sound.state : null }); })()`).then(JSON.parse);
  w.until = async (test, what, maxS = 400) => {
    const end = Date.now() + maxS * 1000;
    for (;;) {
      const r = await w.read();
      if (test(r)) return r;
      if (args.verbose && Date.now() - (w.said || 0) > 2000) { w.said = Date.now(); console.log('  ' + name + ' ' + JSON.stringify({ n: r.n, phase: r.phase, stage: r.stage, gameT: r.gameT && +r.gameT.toFixed(1), target: r.target && +r.target.toFixed(1), size: r.size, rung: r.rung })); }
      if (r.state === 'aborted') throw new Error(name + ': the engine aborted while waiting for ' + what);
      if (Date.now() > end) throw new Error(name + ': timeout waiting for ' + what + ' (' + JSON.stringify(r).slice(0, 400) + ')');
      await sleep(150);
    }
  };
  w.shot = async (file) => {
    const png = await w.cdp('Page.captureScreenshot', { format: 'png' });
    fs.writeFileSync(path.join(out, file), Buffer.from(png.data, 'base64'));
    return file;
  };
  w.tap = async (x, y) => {
    if (desk) { for (const type of ['mousePressed', 'mouseReleased']) await w.cdp('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 }); }
    else { await w.cdp('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y, id: 1 }] }); await w.cdp('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }); }
  };
  await w.cdp('Page.navigate', { url });
  return w;
}

const checks = [];
const check = (name, ok, detail) => { checks.push({ name, ok: !!ok, detail }); console.log((ok ? 'ok   ' : 'FAIL ') + name + (detail !== undefined ? ': ' + (typeof detail === 'string' ? detail : JSON.stringify(detail)) : '')); };
const report = { mode: args.mode, window: (desk ? 'desktop ' : 'phone ') + W + 'x' + H + (mob ? '@' + DPR : ''), checks, shots: [] };
let shotNo = 0;
const shot = async (w, name) => { const f = String(++shotNo).padStart(2, '0') + '-' + name + '.png'; report.shots.push(await w.shot(f)); return f; };

// Known console lines: the stock game asks for shadow textures the pack does not carry (as on the duel page).
const KNOWN = [/shadow\d+\.png/, /Failed to load resource.*favicon/, /favicon\.ico/];
const unknownConsole = (w) => w.console.filter((l) => !KNOWN.some((k) => k.test(l)));

const at = /^(\d+):(-?[\d.]+)$/.exec(args.at || (args.mode === 'run' ? '6:-8' : '5:30'));
const first = sched.match(Number(at[1]));
const shift = Math.round(first.start + Number(at[2]) * 1000 - Date.now());
const query = (extra) => base + (args.mode === 'match' ? '?match=' + first.n : '?shift=' + shift) + (extra ? '&' + extra : '') + (args.query ? '&' + args.query : '');
report.match = { n: first.n, variant: first.game.variant, seed: first.game.seed, end: first.game.end, line: first.game.line };
console.log('livetest ' + args.mode + ': match #' + first.n + ' ' + first.game.variant + ' seed ' + first.game.seed + ' (ends at ' + first.game.end + ' game-s), window ' + report.window);

// the page's elements inside the picture, and whether two of them overlap
const LAYOUT = `(function () { const r = function (id) { const e = document.getElementById(id); if (!e || e.classList.contains('hidden')) return null; const b = e.getBoundingClientRect();
    return b.width ? [Math.round(b.left), Math.round(b.top), Math.round(b.right), Math.round(b.bottom)] : null; };
  return JSON.stringify({ screen: r('screen'), bug: r('bug'), card: r('card'), pickBar: r('pickBar'), top: r('top'), view: [innerWidth, innerHeight], scrollW: document.documentElement.scrollWidth,
    clock: document.getElementById('clock').textContent, sub: document.getElementById('clockSub').textContent, cardText: (document.getElementById('card').innerText || '').replace(/\\s+/g, ' ').slice(0, 300),
    tally: document.getElementById('tally').innerText, results: document.getElementById('results').innerText.replace(/\\s+/g, ' ').slice(0, 300), next: document.getElementById('next').innerText.replace(/\\s+/g, ' '),
    feat: document.getElementById('featBody').innerText.replace(/\\s+/g, ' ').slice(0, 200), bugText: document.getElementById('bug').innerText.replace(/\\s+/g, ' '), legal: document.getElementById('legal').innerText.replace(/\\s+/g, ' ').slice(0, 400),
    src: document.getElementById('src').href }); })()`;
const inside = (a, b) => a && b && a[0] >= b[0] - 1 && a[1] >= b[1] - 1 && a[2] <= b[2] + 1 && a[3] <= b[3] + 1;
const apart = (a, b) => !a || !b || a[2] <= b[0] || b[2] <= a[0] || a[3] <= b[1] || b[3] <= a[1];
async function layout(w, when) {
  const l = JSON.parse(await w.ev(LAYOUT));
  check(when + ': the score strip is inside the picture', inside(l.bug, l.screen), l.bug);
  if (l.card) check(when + ': the card is inside the picture and under the score strip', inside(l.card, l.screen) && apart(l.card, l.bug), l.card);
  if (l.pickBar) check(when + ': the pick bar is inside the picture', inside(l.pickBar, l.screen), l.pickBar);
  check(when + ': nothing wider than the window', l.scrollW <= l.view[0] + 1, l.scrollW + ' of ' + l.view[0]);
  return l;
}

try {
  if (args.mode === 'sync') {
    const gap = Number(args.gap || 20);
    const A = await openWindow('a', query('catchup=600'));
    const tA = Date.now();
    await sleep(gap * 1000);
    const B = await openWindow('b', query('catchup=600'));
    const tB = Date.now();
    const a0 = await A.until((r) => r.stage === 'live', 'window A live');
    const b0 = await B.until((r) => r.stage === 'live', 'window B live');
    report.gapS = (tB - tA) / 1000;
    report.catchup = { a: { seekMs: a0.seekMs, rate: a0.rate, renderer: a0.renderer, loadMs: a0.times }, b: { seekMs: b0.seekMs, rate: b0.rate } };
    check('the second window opened ' + gap + ' s after the first', tB - tA >= gap * 1000, report.gapS + ' s');
    check('both windows show the same match', a0.n === b0.n && a0.n === first.n, [a0.n, b0.n]);
    const readings = [];
    for (let i = 0; i < 5; i++) {
      await sleep(1500);
      const [a, b] = await Promise.all([A.read(), B.read()]);
      // (the two readings are taken a few ms apart: each game time is put on the same wall moment)
      const bAtA = b.gameT + (a.wall - b.wall) / 1000 * sched.speed;
      readings.push({ a: +a.gameT.toFixed(3), b: +b.gameT.toFixed(3), diff: +(a.gameT - bAtA).toFixed(3), lagA: +a.lag.toFixed(3), lagB: +b.lag.toFixed(3), wallDiffMs: a.wall - b.wall });
    }
    report.readings = readings;
    check('the same game time on both, five readings (within 1 game-s)', readings.every((r) => Math.abs(r.diff) <= 1), readings.map((r) => r.diff));
    check('both within 1 game-s of the clock', readings.every((r) => Math.abs(r.lagA) <= 1 && Math.abs(r.lagB) <= 1), readings.map((r) => [r.lagA, r.lagB]));
    report.shots.push(await A.shot('01-a-live.png'), await B.shot('02-b-live.png'));
    // the same state: freeze both on the step that reaches T, compare every object
    const T = Math.ceil(Math.max(readings[4].a, readings[4].b)) + 8;
    const state = async (w) => {
      await w.ev(`(function () { const f = ${FRAME}; f.acweb.frozenAt = null; f.Module._acweb_freeze_at(${T}); return 1; })()`);
      const end = Date.now() + 60000;
      while (await w.ev(`${FRAME}.acweb.frozenAt`) == null) { if (Date.now() > end) throw new Error('no freeze at ' + T); await sleep(50); }
      const s = JSON.parse(await w.ev(`(function () { const f = ${FRAME}; f.Module._acweb_objects(); return JSON.stringify({ at: f.acweb.frozenAt, objects: f.Module.acwebObjects }); })()`));
      s.sha = crypto.createHash('sha256').update(JSON.stringify(s.objects)).digest('hex');
      return s;
    };
    const [sa, sb] = await Promise.all([state(A), state(B)]);
    fs.writeFileSync(path.join(out, 'state-a.json'), JSON.stringify(sa));
    fs.writeFileSync(path.join(out, 'state-b.json'), JSON.stringify(sb));
    report.state = { T, atA: sa.at, atB: sb.at, objects: sa.objects.length, shaA: sa.sha, shaB: sb.sha };
    check('frozen on the same step (game-s ' + T + ')', sa.at === sb.at, [sa.at, sb.at]);
    check('the same state: ' + sa.objects.length + ' objects, checksum ' + sa.sha.slice(0, 16), sa.sha === sb.sha && sa.objects.length > 5, sb.sha.slice(0, 16));
    for (const w of [A, B]) await w.ev(`(function () { const f = ${FRAME}; f.acweb.frozenAt = null; f.Module._acweb_freeze(0); return 1; })()`);
    const ra = await A.until((r) => r.result && r.line, 'the result on A');
    const rb = await B.until((r) => r.result && r.line, 'the result on B');
    report.result = { a: ra.line, b: rb.line, table: first.game.line };
    check('the referee\'s line is the same on both', ra.line === rb.line, ra.line.slice(0, 60));
    check('and it is the table\'s (the instrument\'s) line', ra.line === first.game.line && ra.mismatch === false && rb.mismatch === false, first.game.line.slice(0, 60));
    report.shots.push(await A.shot('03-a-result.png'), await B.shot('04-b-result.png'));
    for (const w of [A, B]) { const u = unknownConsole(w); check('console clean on ' + w.name, u.length === 0, u.slice(0, 5)); }
  } else if (args.mode === 'run') {
    const w = await openWindow('w', query(''));
    const r0 = await w.until((r) => r.n === first.n && r.stage === 'hold', 'the stage loaded and holding before the start', 120);
    report.start = { preset: r0.preset, rung: r0.rung, size: r0.size, renderer: r0.renderer, times: r0.times };
    check('opened in the intermission: the stage waits for the start', r0.phase === 'pre' && r0.gameT < 0.5, { phase: r0.phase, gameT: r0.gameT });
    let l = await layout(w, 'before the match');
    await shot(w, 'pre');
    // pick Blue on the card
    const btn = JSON.parse(await w.ev(`(function () { const b = document.querySelector('#card .pickBtn.b').getBoundingClientRect(); return JSON.stringify([b.left + b.width / 2, b.top + b.height / 2]); })()`));
    await w.tap(btn[0], btn[1]);
    await sleep(400);
    const picked = JSON.parse(await w.ev('localStorage.getItem("aclive.v1")'));
    check('a tap on the Blue card picks Blue', picked && picked.picks[first.n] && picked.picks[first.n].side === 1, picked && picked.picks);
    await shot(w, 'picked');
    const live = await w.until((r) => r.stage === 'live' && r.gameT > 6, 'the match running');
    check('the match starts on the clock (within 1 game-s)', Math.abs(live.lag) <= 1, live.lag);
    l = await layout(w, 'in the match');
    check('the pick bar is offered in the first seconds', !!l.pickBar, l.pickBar);
    await shot(w, 'play-early');
    await w.until((r) => r.gameT > Math.min(first.game.end * 0.6, 70), 'the middle of the match');
    l = await layout(w, 'mid-match');
    check('no card over the picture during the match', !l.card, l.cardText);
    // the sound switch (the bar's button works the stage's mixer; the choice is kept for the next matches' frames)
    const sb = JSON.parse(await w.ev(`(function () { const b = document.getElementById('bSound').getBoundingClientRect(); return JSON.stringify([b.left + b.width / 2, b.top + b.height / 2]); })()`));
    await w.tap(sb[0], sb[1]);
    await sleep(1200);
    report.sound = { afterTap: (await w.read()).sound, button: await w.ev('document.getElementById("bSound").textContent') };
    check('the Sound button switches the stage\'s sound on', report.sound.afterTap === 'on' && /on/.test(report.sound.button), report.sound);
    report.midBug = l.bugText;
    await shot(w, 'play-mid');
    const res = await w.until((r) => r.result && r.line, 'the result');
    await sleep(600);
    check('the result is the table\'s (the instrument\'s) line', res.line === first.game.line && res.mismatch === false, res.line.slice(0, 70));
    check('the match ended at the table\'s game time (the engine\'s own end comes 3 game-s after the referee\'s line)', res.gameT - first.game.end > 0 && res.gameT - first.game.end < 4.5, [res.gameT, first.game.end]);
    l = await layout(w, 'at the result');
    const won = first.game.winner === 1;
    check('the card says ' + (won ? '"You called it"' : '"Not this time"'), new RegExp(won ? 'You called it' : 'Not this time').test(l.cardText), l.cardText);
    const tally = JSON.parse(await w.ev('localStorage.getItem("aclive.v1")'));
    check('the tally counts it', tally.called === (won ? 1 : 0) && tally.missed === (won ? 0 : 1), { called: tally.called, missed: tally.missed, streak: tally.streak });
    report.result = { line: res.line, card: l.cardText, tally: l.tally };
    await shot(w, 'result');
    const nx = sched.match(first.n + 1);
    const pre = await w.until((r) => r.n === nx.n && r.phase === 'pre', 'the intermission before match #' + nx.n, 60);
    check('the next match is another frame', pre.frames === 2, pre.frames);
    await w.until((r) => r.n === nx.n && r.stage === 'hold', 'the next stage loaded', 60);
    l = await layout(w, 'in the intermission');
    check('the last result is listed', new RegExp('#' + first.n).test(l.results), l.results);
    await shot(w, 'intermission');
    const go = await w.until((r) => r.n === nx.n && r.stage === 'live' && r.gameT > 12, 'the next match running', 90);
    check('the next match starts on the clock (within 1 game-s)', Math.abs(go.lag) <= 1 && go.seeks === 0, { lag: go.lag, seeks: go.seeks });
    report.sound.nextMatch = go.sound;
    check('the sound stays on in the next match\'s frame, without another tap', go.sound === 'on', go.sound);
    l = await layout(w, 'in the next match');
    report.end = { rung: go.rung, size: go.size, next: l.next, feat: l.feat, legal: l.legal, src: l.src };
    await shot(w, 'next-match');
    // the whole page, scrolled: the panels and the footer
    await w.ev('window.scrollTo(0, document.documentElement.scrollHeight)');
    await sleep(300);
    await shot(w, 'panels');
    check('the footer names the copyright, the GPL, no warranty and the source at a commit',
      /Daniel Roux/.test(l.legal) && /General Public License/.test(l.legal) && /NO WARRANTY/.test(l.legal) && /\/tree\/[0-9a-f]{40}$/.test(l.src), l.src);
    const u = unknownConsole(w);
    check('console clean', u.length === 0, u.slice(0, 5));
    const foreign = requests.filter((p) => !fs.existsSync(path.join(site, path.normalize(p))) && !/favicon/.test(p));
    check('only the page\'s own files were asked for', foreign.length === 0, foreign.slice(0, 5));
  } else if (args.mode === 'match') {
    const w = await openWindow('w', query(''));
    const r0 = await w.until((r) => r.n === first.n && r.stage === 'hold', 'the stage loaded and holding before the start', 120);
    check('the link opens that match before its start', r0.phase === 'pre' && r0.n === first.n, { n: r0.n, phase: r0.phase });
    let l = await layout(w, 'before the match');
    const banner = await w.ev('document.getElementById("banner").classList.contains("hidden") ? "" : document.getElementById("banner").innerText');
    check('the banner says it is not the live channel', /match #\d+.*not the live channel/s.test(banner), banner.replace(/\s+/g, ' '));
    await shot(w, 'match-pre');
    const res = await w.until((r) => r.result && r.line, 'the result');
    check('the result is the table\'s (the instrument\'s) line', res.line === first.game.line && res.mismatch === false, res.line.slice(0, 70));
    await sleep(22000);
    l = await layout(w, 'after the match');
    check('after it: "Watch it again" and "Go to the live channel", no next match', /Watch it again/.test(l.cardText) && /Go to the live channel/.test(l.cardText) && (await w.read()).n === first.n, l.cardText);
    await shot(w, 'match-over');
    const u = unknownConsole(w);
    check('console clean', u.length === 0, u.slice(0, 5));
  } else {
    const w = await openWindow('w', query(''));
    const r = await w.until((x) => x.n === first.n && (x.waiting || x.stage), 'the page\'s choice', 60);
    report.join = { waiting: r.waiting, joined: r.joined, estimateS: r.estimate == null ? null : Math.round(r.estimate / 100) / 10 };
    const l = await layout(w, 'opened mid-match');
    report.join.card = l.cardText;
    await shot(w, 'opened');
    if (r.joined) {
      const t0 = Date.now();
      const done = await w.until((x) => x.stage === 'live', 'the fast-forward to end');
      report.join.liveAfterS = (Date.now() - t0) / 1000;
      report.join.seekMs = done.seekMs; report.join.rate = done.rate; report.join.times = done.times; report.join.gameT = done.gameT;
      check('joined and caught up with the clock', Math.abs(done.lag) <= 1, done.lag);
      await shot(w, 'live');
    } else {
      check('waits for the next match with a countdown', /next match starts in \d+:\d\d/.test(l.cardText), l.cardText);
    }
    console.log(JSON.stringify(report.join));
  }
} catch (e) {
  check('ran to the end', false, String(e && e.message || e));
  for (const w of wins) { try { await w.shot('error-' + w.name + '.png'); } catch (e2) { /* gone */ } }
}
const failed = checks.filter((c) => !c.ok).length;
report.failed = failed;
fs.writeFileSync(path.join(out, 'livetest.json'), JSON.stringify(report, null, 1));
console.log('livetest ' + args.mode + ': ' + (checks.length - failed) + ' of ' + checks.length + ' checks passed');
cleanup();
process.exit(failed ? 1 : 0);
