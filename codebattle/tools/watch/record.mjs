#!/usr/bin/env node
// Records a duel from a built duel page in headless Chrome (GPU, no window) as a video whose clock is the game's:
// one second of video = one game-second, whatever the host's load. Also keeps the game's unit trace
// (COLOBOT_UNITTRACE=1) from the page's console, so every claim about the video can be checked against the same game.
// No npm dependencies: Node >= 22, a Chrome binary (puppeteer's cache by default, or CHROME=), ffmpeg.
//
//   node record.mjs --site <built duel dir> --out <dir> --name <clip> --seed N [--query 'variant=..&rules=..']
//                   [--until 300] [--res 1280x720] [--speed 1] [--rate 8] [--pin ex,ey,ez,lx,ly,lz] [--small 768x432@2]
//
//   --pin     a fixed camera for the whole game (metres; x east, y up, z north) instead of the director's
//   --rate    pictures taken per real second at most (default 8)
//   --small   also write <name>-small.mp4 at that size and frame rate (what a reviewer is sent; default 768x432@2)
// Out: <name>.mp4 (10 frames/s, no sound), <name>-small.mp4, <name>.trace.log (engine log with ACTR lines),
//      <name>.json (url query, camera, frames, game time covered, the result if the game ended).
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const a = process.argv[i];
  if (!a.startsWith('--')) { console.error('unexpected argument ' + a); process.exit(2); }
  args[a.slice(2)] = process.argv[++i];
}
if (!args.site || !args.out || !args.name || !args.seed) { console.error('usage: record.mjs --site <dir> --out <dir> --name <clip> --seed N [options] (see the header)'); process.exit(2); }
const [resW, resH] = (args.res || '1280x720').split('x').map(Number);
const until = Number(args.until || 300), speed = Number(args.speed || 1), rate = Number(args.rate || 8);
const small = /^(\d+)x(\d+)@([\d.]+)$/.exec(args.small || '768x432@2');
const out = path.resolve(args.out), name = args.name;
fs.mkdirSync(out, { recursive: true });
const frameDir = fs.mkdtempSync(path.join(out, name + '-frames-'));

function findChrome() {
  if (process.env.CHROME) return process.env.CHROME;
  const base = path.join(os.homedir(), '.cache/puppeteer/chrome');
  for (const v of (fs.existsSync(base) ? fs.readdirSync(base).sort() : []).reverse()) {
    const p = path.join(base, v, 'chrome-linux64/chrome');
    if (fs.existsSync(p)) return p;
  }
  for (const p of ['/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser']) if (fs.existsSync(p)) return p;
  throw new Error('no Chrome found: set CHROME');
}
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };
const site = path.resolve(args.site);
const server = http.createServer((req, res) => {
  let rel = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (rel.endsWith('/')) rel += 'index.html';
  const file = path.join(site, path.normalize(rel));
  if (!file.startsWith(site)) { res.writeHead(403).end(); return; }
  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404).end('not found'); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(buf);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'acrec-'));
const chrome = spawn(findChrome(), [
  ...(process.env.CHROME_SANDBOX === '1' ? [] : ['--no-sandbox']),
  '--headless=new', '--remote-debugging-port=0', '--user-data-dir=' + profile, '--no-first-run', '--no-default-browser-check',
  '--window-size=' + resW + ',' + (resH + 120), '--hide-scrollbars', '--mute-audio', '--ignore-gpu-blocklist', '--enable-gpu',
  '--use-angle=gl-egl', '--use-gl=angle', '--disable-background-timer-throttling', '--disable-renderer-backgrounding', 'about:blank',
], { stdio: ['ignore', 'ignore', 'pipe'] });
let done = false;
function cleanup() {
  if (done) return;
  done = true;
  try { chrome.kill('SIGKILL'); } catch (e) { /* gone */ }
  server.close();
  try { fs.rmSync(profile, { recursive: true, force: true }); } catch (e) { /* ignore */ }
}
process.on('exit', cleanup);
process.on('SIGINT', () => { cleanup(); process.exit(130); });
process.on('SIGTERM', () => { cleanup(); process.exit(143); });
const wsUrl = await new Promise((resolve, reject) => {
  let buf = '';
  chrome.stderr.on('data', (d) => { buf += d; const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf); if (m) resolve(m[1]); });
  chrome.on('exit', (c) => reject(new Error('Chrome exited (' + c + ')')));
  setTimeout(() => reject(new Error('Chrome did not start')), 30000);
});
const ws = new WebSocket(wsUrl);
await new Promise((r, j) => { ws.onopen = r; ws.onerror = () => j(new Error('DevTools socket failed')); });
let nextId = 1;
const pending = new Map();
const traceLog = fs.createWriteStream(path.join(out, name + '.trace.log'));
ws.onmessage = (ev) => {
  const msg = JSON.parse(ev.data);
  if (msg.id && pending.has(msg.id)) {
    const { resolve, reject } = pending.get(msg.id);
    pending.delete(msg.id);
    if (msg.error) reject(new Error(msg.error.message)); else resolve(msg.result);
  } else if (msg.method === 'Runtime.consoleAPICalled') {
    traceLog.write(msg.params.args.map((a) => (a.value !== undefined ? String(a.value) : a.description || '')).join(' ') + '\n');
  }
};
const send = (method, params = {}, sessionId) => new Promise((resolve, reject) => {
  const id = nextId++;
  pending.set(id, { resolve, reject });
  ws.send(JSON.stringify({ id, method, params, sessionId }));
});
const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
const cdp = (method, params) => send(method, params, sessionId);
async function evaluate(expression) {
  const r = await cdp('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
  if (r.exceptionDetails) throw new Error('page: ' + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
  return r.result.value;
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
await cdp('Page.enable');
await cdp('Runtime.enable');
await cdp('Emulation.setDeviceMetricsOverride', { width: resW, height: resH + 120, deviceScaleFactor: 1, mobile: false });
// Before any page script: no page hints over the picture, and the unit trace switched on in the engine's environment.
await cdp('Page.addScriptToEvaluateOnNewDocument', { source: `
  document.addEventListener('DOMContentLoaded', function () {
    const st = document.createElement('style');
    st.textContent = '#hint, #camChip, #camHelp { display: none !important; }';
    document.head.appendChild(st);
  });
  (function () {
    let mod;
    Object.defineProperty(window, 'Module', { configurable: true, enumerable: true,
      get: function () { return mod; },
      set: function (m) {
        mod = m; window.__recModule = m;
        if (m && m.preRun) m.preRun.push(function (mm) { (mm.ENV || m.ENV).COLOBOT_UNITTRACE = '1'; });
      } });
  })();` });
const query = 'seed=' + Number(args.seed) + '&res=' + resW + 'x' + resH + '&speed=' + speed + '&quality=high&freecam=0' + (args.query ? '&' + args.query : '');
const t0 = Date.now();
await cdp('Page.navigate', { url: 'http://127.0.0.1:' + server.address().port + '/?' + query });
for (;;) {
  if (await evaluate('!!(window.acweb && window.acweb.levelLoaded)')) break;
  if (Date.now() - t0 > 180000) throw new Error('the level did not load');
  await sleep(100);
}
if (args.pin) await evaluate('__recModule._acweb_camera(1,' + args.pin.split(',').map(Number).join(',') + '); 1');
const rect = JSON.parse(await evaluate('(function () { var r = document.getElementById("canvas").getBoundingClientRect(); return JSON.stringify({ x: r.x, y: r.y, width: r.width, height: r.height }); })()'));
const frames = [];
let result = null;
for (;;) {
  const w0 = Date.now();
  const st = JSON.parse(await evaluate('JSON.stringify([__recModule._acweb_gametime(), acweb.result == null ? null : acweb.result, acweb.state])'));
  if (st[1] != null) { result = st[1]; break; }
  if (st[0] >= until || st[2] === 'aborted') break;
  const shot = await cdp('Page.captureScreenshot', { format: 'jpeg', quality: 92, clip: { x: rect.x, y: rect.y, width: rect.width, height: rect.height, scale: 1 } });
  const file = 'f' + String(frames.length).padStart(6, '0') + '.jpg';
  fs.writeFileSync(path.join(frameDir, file), Buffer.from(shot.data, 'base64'));
  frames.push([file, st[0]]);
  const left = 1000 / rate - (Date.now() - w0);
  if (left > 0) await sleep(left);
}
const info = JSON.parse(await evaluate('JSON.stringify({ renderer: acweb.renderer, variant: acweb.variant, rules: acweb.rules || null, seed: acweb.seed, size: acweb.size, build: (window.ACWEB_BUILD || {}).commit })'));
await sleep(300);
traceLog.end();
cleanup();
// The video's clock is the game's: every picture is shown from its own game time to the next one's.
let list = '';
for (let i = 0; i < frames.length; i++) {
  const d = i + 1 < frames.length ? frames[i + 1][1] - frames[i][1] : 0.1;
  list += "file '" + frames[i][0] + "'\nduration " + Math.max(i === 0 ? d + frames[0][1] : d, 0.001).toFixed(4) + '\n';
}
if (frames.length) list += "file '" + frames[frames.length - 1][0] + "'\n";
fs.writeFileSync(path.join(frameDir, 'list.txt'), list);
const ff = (a) => { const r = spawnSync('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-y', ...a], { stdio: 'inherit' }); if (r.status !== 0) throw new Error('ffmpeg failed'); };
const mp4 = path.join(out, name + '.mp4');
ff(['-f', 'concat', '-safe', '0', '-i', path.join(frameDir, 'list.txt'), '-vf', 'fps=10', '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '20', '-pix_fmt', 'yuv420p', '-an', '-map_metadata', '-1', '-movflags', '+faststart', mp4]);
if (small) ff(['-i', mp4, '-vf', 'fps=' + small[3] + ',scale=' + small[1] + ':' + small[2] + ':flags=lanczos', '-c:v', 'libx264', '-preset', 'medium', '-crf', '20', '-pix_fmt', 'yuv420p', '-an', '-map_metadata', '-1', '-movflags', '+faststart', path.join(out, name + '-small.mp4')]);
fs.rmSync(frameDir, { recursive: true, force: true });
const gaps = frames.slice(1).map((f, i) => f[1] - frames[i][1]).sort((a, b) => a - b);
const meta = { name, query, pin: args.pin || null, camera: args.pin ? 'fixed' : 'director', frames: frames.length, gameFrom: frames.length ? frames[0][1] : null, gameTo: frames.length ? frames[frames.length - 1][1] : null,
  medianGapS: gaps.length ? gaps[gaps.length >> 1] : null, maxGapS: gaps.length ? gaps[gaps.length - 1] : null, result, page: info, wallSeconds: Math.round((Date.now() - t0) / 1000), loadavg: os.loadavg() };
fs.writeFileSync(path.join(out, name + '.json'), JSON.stringify(meta, null, 1));
console.log('record: ' + name + ': ' + frames.length + ' pictures, game-s ' + meta.gameFrom + ' to ' + meta.gameTo + ', largest gap ' + meta.maxGapS + ' s, ' + meta.wallSeconds + ' s');
process.exit(0);
