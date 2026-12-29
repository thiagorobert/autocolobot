#!/usr/bin/env node
// The duel page's camera and overlays in a phone-sized Chrome window (touch, a phone's user agent, so the page picks
// its phone preset): does everything fit, and does the touch camera work there. Complements camtest.mjs (desktop
// window, every input) and capture.mjs --mobile (frame rate, reference views).
//
//   node phonecam.mjs --site <built duel dir> --out <dir> [--mobile 412x915@2.625] [--seed 1001] [--query 'stats=1']
//                     [--no-ladder] [--no-end] [--chrome <binary>] [--angle gl-egl]
//                     [--end-by 400]   game-s by which the duel must have ended (seed 1001 ended at 390 until round 26)
//
// Checks: the page starts on the phone preset and rung; the bar, the stats box, the hint, the camera's chip and
// controls panel and the result card lie inside the window and do not cover each other (at the start, with the free
// camera, following a unit, at the result, with the result card shrunk); a double-tap takes the camera, one finger
// looks, two fingers dragged fly, a pinch flies forward / back (free) and zooms (follow), a tap on a unit follows it;
// the quality ladder steps down when the page's thread is slowed (DevTools CPU throttling), without lowering the
// resolution (the made-up-readings test of that rule: capture.mjs --eval ladder-rule.js), and comes back up after
// (skipped with --no-ladder); the duel plays to its result with the camera in use (--no-end skips that).
// Out: NN-<name>.png (the whole window), phonecam.json, console.log. Exit 1 if a check failed.
//
//   --sweep <poses.json>  instead of the checks: fly the free camera through a list of poses and save a picture of
//       each (looking for holes, seams and pops where the director never goes). A pose: { name, t (game-s, frozen
//       there), x, z (metres; or fx, fz = fractions of the map's half size, -1..1), h (metres above the ground or
//       the water under it; or y = absolute), yaw, pitch (degrees; yaw 0 looks along +z, 90 along +x), follow
//       (optional: { team, type } = the follow camera on that unit, with dist / yaw / pitch) }. The pose goes through
//       accam.js, so its limits apply (height, ceiling, map edge): sweep.json has where the camera really was, the
//       ground under it and the frame time there.
//   --desktop WxH  a desktop window of that canvas size instead of the phone (no touch, the desktop preset).
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const k = process.argv[i].replace(/^--/, '');
  if (['no-ladder', 'no-end'].includes(k)) args[k] = true; else args[k] = process.argv[++i];
}
if (!args.site || !args.out) { console.error('usage: phonecam.mjs --site <dir> --out <dir> [options] (see the header)'); process.exit(2); }
const desk = args.desktop ? /^(\d+)x(\d+)$/.exec(args.desktop) : null;
const mob = desk ? [0, desk[1], String(Number(desk[2]) + 120), '1'] : /^(\d+)x(\d+)@([\d.]+)$/.exec(args.mobile || '412x915@2.625');
if (!mob) { console.error('--mobile WxH@DPR'); process.exit(2); }
const W = Number(mob[1]), H = Number(mob[2]), DPR = Number(mob[3]);
const seed = Number(args.seed || 1001);
const out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const consoleLog = fs.createWriteStream(path.join(out, 'console.log'));

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };
const server = http.createServer((req, res) => {
  let rel = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (rel.endsWith('/')) rel += 'index.html';
  const file = path.join(path.resolve(args.site), path.normalize(rel));
  if (!file.startsWith(path.resolve(args.site))) { res.writeHead(403).end(); return; }
  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404).end('not found'); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(buf);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const url = 'http://127.0.0.1:' + server.address().port + '/?seed=' + seed + '&' + (args.query !== undefined ? args.query : 'stats=1');

const findChrome = () => {
  if (args.chrome || process.env.CHROME) return args.chrome || process.env.CHROME;
  const base = path.join(os.homedir(), '.cache/puppeteer/chrome');
  for (const v of (fs.existsSync(base) ? fs.readdirSync(base).sort() : []).reverse()) {
    const p = path.join(base, v, 'chrome-linux64/chrome');
    if (fs.existsSync(p)) return p;
  }
  throw new Error('no Chrome found: pass --chrome');
};
const angle = args.angle || 'gl-egl';
const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'acphone-'));
const chrome = spawn(findChrome(), [...(process.env.CHROME_SANDBOX === '1' ? [] : ['--no-sandbox']), '--headless=new', '--password-store=basic', '--remote-debugging-port=0',
  '--user-data-dir=' + profile, '--no-first-run', '--window-size=' + W + ',' + H, '--hide-scrollbars', '--mute-audio',
  '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=' + angle, ...(angle === 'swiftshader' ? ['--enable-unsafe-swiftshader'] : ['--use-gl=angle']),
  '--disable-background-timer-throttling', '--disable-renderer-backgrounding', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
let finished = false;
function cleanup() {
  if (finished) return;
  finished = true;
  try { chrome.kill('SIGKILL'); } catch (e) { /* gone */ }
  try { fs.rmSync(profile, { recursive: true, force: true }); } catch (e) { /* ignore */ }
  server.close();
}
process.on('exit', cleanup);
process.on('SIGINT', () => { cleanup(); process.exit(130); });
process.on('SIGTERM', () => { cleanup(); process.exit(143); });

const wsUrl = await new Promise((resolve, reject) => {
  let buf = '';
  chrome.stderr.on('data', (d) => { buf += d; const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf); if (m) resolve(m[1]); });
  setTimeout(() => reject(new Error('Chrome did not start: ' + buf.slice(-300))), 30000);
});
const ws = new WebSocket(wsUrl);
await new Promise((r, j) => { ws.onopen = r; ws.onerror = () => j(new Error('DevTools socket failed')); });
let nextId = 1;
const pending = new Map();
ws.onmessage = (e) => {
  const msg = JSON.parse(e.data);
  if (msg.id && pending.has(msg.id)) { const p = pending.get(msg.id); pending.delete(msg.id); if (msg.error) p.reject(new Error(msg.error.message)); else p.resolve(msg.result); }
  else if (msg.method === 'Runtime.consoleAPICalled') consoleLog.write(msg.params.args.map((a) => (a.value !== undefined ? String(a.value) : a.description || '')).join(' ') + '\n');
  else if (msg.method === 'Runtime.exceptionThrown') consoleLog.write('[exception] ' + JSON.stringify(msg.params.exceptionDetails).slice(0, 600) + '\n');
};
const send = (method, params = {}, sessionId) => new Promise((resolve, reject) => { const id = nextId++; pending.set(id, { resolve, reject }); ws.send(JSON.stringify({ id, method, params, sessionId })); });
const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
const cdp = (method, params) => send(method, params, sessionId);
await cdp('Page.enable'); await cdp('Runtime.enable');
await cdp('Emulation.setDeviceMetricsOverride', desk ? { width: W, height: H, deviceScaleFactor: 1, mobile: false } : { width: W, height: H, deviceScaleFactor: DPR, mobile: true,
  screenOrientation: W > H ? { type: 'landscapePrimary', angle: 90 } : { type: 'portraitPrimary', angle: 0 } });
if (!desk) await cdp('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
if (!desk) await cdp('Emulation.setUserAgentOverride', { userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36',
  platform: 'Linux armv81', userAgentMetadata: { platform: 'Android', platformVersion: '14', architecture: '', model: 'Pixel 8a', mobile: true } });

const ev = async (expression) => {
  const r = await cdp('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
  if (r.exceptionDetails) throw new Error('page: ' + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
  return r.result.value;
};
const touch = (type, points) => cdp('Input.dispatchTouchEvent', { type: { start: 'touchStart', move: 'touchMove', end: 'touchEnd' }[type],
  touchPoints: points.map((p, i) => ({ x: p[0], y: p[1], id: i + 1 })) });
let shotNo = 0;
const shots = [];
async function shot(name, clip) {
  const f = String(++shotNo).padStart(2, '0') + '-' + name + '.png';
  const png = await cdp('Page.captureScreenshot', clip ? { format: 'png', clip: Object.assign({ scale: 1 }, clip) } : { format: 'png' });
  fs.writeFileSync(path.join(out, f), Buffer.from(png.data, 'base64'));
  shots.push(f);
  return f;
}
async function waitFor(expression, what, maxS = 300) {
  const end = Date.now() + maxS * 1000;
  for (;;) {
    if (await ev(expression)) return;
    if (Date.now() > end) throw new Error('timeout waiting for ' + what);
    if (await ev('window.acweb ? acweb.state : ""') === 'aborted') throw new Error('the engine aborted while waiting for ' + what);
    await sleep(100);
  }
}
const frames = (n) => ev('new Promise(function (r) { var n = ' + n + '; (function f() { if (n-- <= 0) r(1); else requestAnimationFrame(f); })(); })');
const cam = async () => JSON.parse(await ev('JSON.stringify(acweb.cam)'));
const gameTime = () => ev('Module._acweb_gametime()');
const r3 = (x) => (typeof x === 'number' ? Math.round(x * 1000) / 1000 : Array.isArray(x) ? x.map(r3) : x);
const checks = [];
let failed = 0;
function check(name, ok, data) {
  checks.push({ name, ok: !!ok, data });
  if (!ok) failed++;
  console.log((ok ? '  ok   ' : '  FAIL ') + name + '  ' + JSON.stringify(data === undefined ? {} : data).slice(0, 400));
}
const wrap = (x) => Math.atan2(Math.sin(x), Math.cos(x));
const dirOf = (c) => { const k = Math.cos(c.pitch); return [Math.sin(c.yaw) * k, Math.sin(c.pitch), Math.cos(c.yaw) * k]; };
const sub = (a, b) => a.map((x, i) => x - b[i]);
const dot = (a, b) => a.reduce((s, x, i) => s + x * b[i], 0);

// The overlays that are showing, as rectangles in CSS pixels: each must lie inside the window, and no two may
// cover each other (more than 2 px). The canvas is listed for the report only.
const IDS = ['bar', 'stats', 'hint', 'camChip', 'camHelp', 'result', 'sndHint', 'fsExit', 'canvas'];
async function layout(name, opts = {}) {
  const rects = JSON.parse(await ev(`JSON.stringify(${JSON.stringify(IDS)}.map(function (id) {
    const e = document.getElementById(id); if (!e) return null;
    const cs = getComputedStyle(e), r = e.getBoundingClientRect();
    if (cs.display === 'none' || cs.visibility === 'hidden' || Number(cs.opacity) < 0.05 || r.width < 1 || r.height < 1) return null;
    return { id: id, x: r.left, y: r.top, w: r.width, h: r.height, text: (e.textContent || '').slice(0, 60) };
  }).filter(Boolean))`));
  const vw = await ev('window.innerWidth'), vh = await ev('window.innerHeight');
  const outside = rects.filter((r) => r.x < -1 || r.y < -1 || r.x + r.w > vw + 1 || r.y + r.h > vh + 1).map((r) => r.id);
  const over = [];
  const ov = rects.filter((r) => r.id !== 'canvas');
  for (let i = 0; i < ov.length; i++) for (let j = i + 1; j < ov.length; j++) {
    const a = ov[i], b = ov[j];
    const ix = Math.min(a.x + a.w, b.x + b.w) - Math.max(a.x, b.x), iy = Math.min(a.y + a.h, b.y + b.h) - Math.max(a.y, b.y);
    if (ix > 2 && iy > 2) over.push(a.id + ' / ' + b.id + ' (' + Math.round(ix) + 'x' + Math.round(iy) + ')');
  }
  const scroll = await ev('document.documentElement.scrollWidth > window.innerWidth + 1 || document.documentElement.scrollHeight > window.innerHeight + 1');
  const want = opts.want || [];
  const missing = want.filter((id) => !rects.some((r) => r.id === id));
  const f = await shot(name);
  check('layout, ' + name + ': everything inside the window, nothing covered' + (want.length ? ', shows ' + want.join(' + ') : ''),
    !outside.length && !over.length && !scroll && !missing.length,
    { outside, over, scroll, missing, shown: rects.map((r) => r.id + ' ' + Math.round(r.x) + ',' + Math.round(r.y) + ' ' + Math.round(r.w) + 'x' + Math.round(r.h)), shot: f });
  return rects;
}

// --sweep: the free (or follow) camera at each pose, the game frozen at the pose's time.
async function sweep(spec) {
  const poses = spec.poses || spec, res = [];
  const bounds = await ev('Module._acweb_bounds()');
  const water = spec.water;
  let frozenT = -1;
  for (const p of poses.slice().sort((a, b) => (a.t || 0) - (b.t || 0))) {
    const t = p.t || 30;
    if (t !== frozenT) {
      await ev('acweb.frozenAt = null, Module._acweb_freeze(0), Module._acweb_speed(8), Module._acweb_freeze_at(' + t + '), 1');
      await waitFor('acweb.frozenAt != null', 'the freeze at ' + t, 300);
      frozenT = t;
      await ev('Module._acweb_speed(acweb.speed), 1');
    }
    if ((await cam()).mode === 'auto') { await ev('acweb.camApi.enter(), acweb.camApi.hideHelp(true), 1'); await frames(3); }
    if (p.follow) {
      const id = await ev(`(function () { const u = acweb.camApi.units().filter(function (u) { return u[2] === ${p.follow.team} && (${p.follow.type || 0} === 0 || u[1] === ${p.follow.type || 0}) && (${p.follow.mobile ? 1 : 0} === 0 || u[11]); })[0];
        if (!u) return -1; acweb.camApi.follow(u); return u[0]; })()`);
      if (id < 0) { res.push({ name: p.name, skipped: 'no such unit' }); await ev('acweb.camApi.toFree(), 1'); continue; }
      await sleep(1300);
      if (p.dist) await ev('acweb.cam.followDist = ' + p.dist + ', 1');
      if (p.ride) await ev('acweb.camApi.ride(), 1');
      await sleep(900);
    } else {
      if ((await cam()).mode === 'follow') { await ev('acweb.camApi.toFree(), 1'); await frames(2); }
      const x = p.fx !== undefined ? p.fx * bounds : p.x, z = p.fz !== undefined ? p.fz * bounds : p.z;
      const g = await ev('Module._acweb_ground(' + x + ',' + z + ')');
      const y = p.y !== undefined ? p.y : g + (p.h || 2);
      await ev(`(function () { const s = acweb.cam; s.pos[0] = ${x}; s.pos[1] = ${y}; s.pos[2] = ${z}; s.vel[0] = s.vel[1] = s.vel[2] = 0;
        s.yaw = ${(p.yaw || 0) * Math.PI / 180}; s.pitch = ${(p.pitch || 0) * Math.PI / 180}; })(), 1`);
    }
    await frames(12);
    for (let i = 0, y0 = 1e9; i < 40; i++) {            // a pose outside the limits: wait until the camera has settled
      const y = (await cam()).pos[1];
      if (Math.abs(y - y0) < 0.02) break;
      y0 = y; await sleep(150);
    }
    const c = await cam();
    const ms = await ev('new Promise(function (r) { var n = 40, t0 = performance.now(); (function f() { if (n-- <= 0) r((performance.now() - t0) / 40); else requestAnimationFrame(f); })(); })');
    const rect = JSON.parse(await ev('(function () { const r = canvas.getBoundingClientRect(); return JSON.stringify({ x: r.left, y: r.top, width: r.width, height: r.height }); })()'));
    const f = await shot(p.name, rect);
    const g2 = await ev('Module._acweb_ground(' + c.pos[0] + ',' + c.pos[2] + ')');
    res.push({ name: p.name, t, pos: r3(c.pos), yaw: r3(c.yaw * 180 / Math.PI), pitch: r3(c.pitch * 180 / Math.PI), ground: r3(g2), mode: c.mode, frameMs: r3(ms), rung: await ev('acweb.rung'), size: await ev('acweb.size'), shot: f });
    console.log('  ' + JSON.stringify(res[res.length - 1]));
  }
  // the ground (or water) height on a 33 x 33 grid over the map, north at the top: to place poses
  const grid = JSON.parse(await ev(`(function () { const b = Module._acweb_bounds(), g = []; for (let j = 16; j >= -16; j--) { const r = []; for (let i = -16; i <= 16; i++) r.push(Math.round(Module._acweb_ground(i / 16 * b, j / 16 * b) * 10) / 10); g.push(r); } return JSON.stringify(g); })()`));
  fs.writeFileSync(path.join(out, 'sweep.json'), JSON.stringify({ bounds, poses: res, grid }, null, 1).replace(/\[\n\s+(-?[\d.]+),/g, '[$1,').replace(/,\n\s+(-?[\d.]+)(?=[,\n])/g, ',$1').replace(/(\d)\n\s+\]/g, '$1]'));
}

let error = null;
const t0 = Date.now();
try {
  await cdp('Page.navigate', { url });
  await waitFor('window.acweb && acweb.levelLoaded && acweb.state === "running" && !!acweb.camApi', 'the level', 240);
  await waitFor('Module._acweb_gametime() > 1.5', 'the game to run', 60);
  const start = JSON.parse(await ev('JSON.stringify({ preset: acweb.preset, phone: acweb.phone, rung: acweb.rung, renderer: acweb.renderer, canvas: [canvas.width, canvas.height], css: [canvas.clientWidth, canvas.clientHeight], dpr: devicePixelRatio, inner: [innerWidth, innerHeight] })'));
  console.log('phonecam: ' + JSON.stringify(start));
  if (args.sweep) { await sweep(JSON.parse(fs.readFileSync(args.sweep, 'utf8'))); throw { done: true }; }
  check('the page starts on the phone preset, rung 2', start.preset === 'phone' && start.phone === true && start.rung === 2, start);
  check('the render size is at most 1.0 megapixel', start.canvas[0] * start.canvas[1] <= 1.0e6 * 1.02, { canvas: start.canvas });
  await layout('start', { want: ['bar', 'stats'] });
  await waitFor('document.getElementById("hint").textContent.indexOf("Double-tap") >= 0', 'the camera hint', 20);
  await frames(3);
  await layout('camera-hint', { want: ['bar', 'stats', 'hint'] });

  // ---- the ladder, both ways ---------------------------------------------------------------------------------
  if (!args['no-ladder']) {
    const rung0 = await ev('acweb.rung'), scale0 = await ev('acweb.scale');
    await cdp('Emulation.setCPUThrottlingRate', { rate: Number(args.throttle || 20) });
    let low = rung0;
    const tEnd = Date.now() + 60000;
    while (Date.now() < tEnd) { await sleep(1000); const r = await ev('acweb.rung'); if (r > low) low = r; if (low >= rung0 + 1 && Date.now() > tEnd - 45000) break; }
    const fpsSlow = await ev('document.getElementById("stats").textContent.split("\\n")[0]');
    await cdp('Emulation.setCPUThrottlingRate', { rate: 1 });
    check('ladder: the rung goes down when the page is slowed', low > rung0, { from: rung0, to: low, stats: fpsSlow });
    // (round 7) a slowed page thread is the game's own work, not the picture's: the resolution is not what goes
    const scaleLow = await ev('acweb.scale');
    check('ladder: and the resolution stays (the page, not the picture, is slow)', scaleLow >= scale0, { from: scale0, to: scaleLow, steps: JSON.parse(await ev('JSON.stringify(acweb.autoQuality.slice(-4))')) });
    // (the readings the ladder judged by: [page-s, ms per frame, ms of it inside the page, frames, rung, the longest frame])
    console.log('phonecam: ladder readings while slowed: ' + await ev('JSON.stringify((acweb.ladderReadings || []).slice(-26))'));
    await layout('ladder-down', { want: ['bar', 'stats'] });
    let up = low;
    const tEnd2 = Date.now() + 90000;
    while (Date.now() < tEnd2) { await sleep(1000); const r = await ev('acweb.rung'); if (r < up) { up = r; if (up <= Math.max(0, low - 2)) break; } }
    check('ladder: and comes back up once it is fast again', up < low, { from: low, to: up, steps: JSON.parse(await ev('JSON.stringify(acweb.autoQuality.slice(-8))')) });
  }

  // ---- the touch camera --------------------------------------------------------------------------------------
  await ev('Module._acweb_speed(8), 1');
  await waitFor('Module._acweb_gametime() >= 92', 'game time 92', 240);
  await ev('Module._acweb_speed(0.25), 1');
  const rect = JSON.parse(await ev('(function () { const r = canvas.getBoundingClientRect(); return JSON.stringify({ x: r.left, y: r.top, w: r.width, h: r.height }); })()'));
  const cx = Math.round(rect.x + rect.w / 2), cy = Math.round(rect.y + rect.h / 2);
  const tap = async (x, y) => { await touch('start', [[x, y]]); await sleep(40); await touch('end', []); };
  const doubleTap = async (x, y) => { await tap(x, y); await sleep(90); await tap(x, y); await sleep(250); };
  await doubleTap(cx, cy + 60);
  let c = await cam();
  check('a double-tap takes the camera', c.mode === 'free' && c.touch === true, { mode: c.mode, touch: c.touch });
  await frames(4);
  await layout('free-first-time', { want: ['bar', 'stats', 'camChip', 'camHelp'] });
  check('the controls panel names the touch gestures', /finger/.test(await ev('document.getElementById("camHelp").textContent')), {});

  let a = await cam();
  await touch('start', [[cx, cy]]);
  for (let i = 1; i <= 8; i++) { await touch('move', [[cx - 12 * i, cy]]); await sleep(16); }
  await touch('end', []);
  await frames(4);
  let b = await cam();
  check('one finger dragged left turns the view left', wrap(b.yaw - a.yaw) < -0.25, { dYaw: r3(wrap(b.yaw - a.yaw)) });

  a = await cam();
  await touch('start', [[cx - 40, cy], [cx + 40, cy]]);
  for (let i = 1; i <= 6; i++) { await touch('move', [[cx - 40, cy - 18 * i], [cx + 40, cy - 18 * i]]); await sleep(16); }
  await sleep(700);
  await touch('end', []);
  await frames(4);
  b = await cam();
  check('two fingers dragged up fly forward', dot(sub(b.pos, a.pos), dirOf(a)) > 3, { moved: r3(dot(sub(b.pos, a.pos), dirOf(a))) });

  // a pinch: the fingers spread = forward, closed = back (the middle stays where it is)
  await sleep(400);
  a = await cam();
  await touch('start', [[cx - 30, cy], [cx + 30, cy]]);
  for (let i = 1; i <= 10; i++) { await touch('move', [[cx - 30 - 9 * i, cy], [cx + 30 + 9 * i, cy]]); await sleep(16); }
  await touch('end', []);
  await sleep(500); await frames(4);
  b = await cam();
  const fwd = dot(sub(b.pos, a.pos), dirOf(a));
  check('free camera: a pinch out flies forward', fwd > 4, { moved: r3(fwd) });
  a = b;
  await touch('start', [[cx - 120, cy], [cx + 120, cy]]);
  for (let i = 1; i <= 10; i++) { await touch('move', [[cx - 120 + 9 * i, cy], [cx + 120 - 9 * i, cy]]); await sleep(16); }
  await touch('end', []);
  await sleep(500); await frames(4);
  b = await cam();
  check('free camera: a pinch in flies back', dot(sub(b.pos, a.pos), dirOf(a)) < -4, { moved: r3(dot(sub(b.pos, a.pos), dirOf(a))) });

  // follow: tap the unit nearest the middle of the view
  await ev('acweb.camApi.followNext(1), 1');           // go to a unit, let go: it is in view, close by
  await sleep(1600);
  await ev('acweb.camApi.toFree(), 1');
  await sleep(300); await frames(3);
  const pick = JSON.parse(await ev(`(function () {
    const r = canvas.getBoundingClientRect();
    return JSON.stringify(acweb.camApi.units().filter(function (u) { return u[8] > 0 && u[11]; }).map(function (u) {
      return { id: u[0], sx: r.left + u[6] * r.width, sy: r.top + u[7] * r.height }; })); })()`));
  let followed = false;
  const onScreen = pick.filter((u) => u.sx > rect.x + 30 && u.sx < rect.x + rect.w - 30 && u.sy > rect.y + 60 && u.sy < rect.y + rect.h - 30);
  if (!onScreen.length) {
    await ev('acweb.camApi.followNext(1), 1'); followed = true;       // nothing in view from here: N's path
    check('a tap on a unit follows it', false, { reason: 'no unit in view to tap', units: pick.length });
  } else {
    const u = onScreen.sort((p, q) => Math.hypot(p.sx - cx, p.sy - cy) - Math.hypot(q.sx - cx, q.sy - cy))[0];
    await tap(Math.round(u.sx), Math.round(u.sy));
    await sleep(700);
    c = await cam();
    followed = c.mode === 'follow';
    check('a tap on a unit follows it', followed && c.follow && c.follow.id === u.id, { want: u.id, got: c.follow && c.follow.id, at: [Math.round(u.sx), Math.round(u.sy)] });
  }
  await sleep(1500); await frames(4);
  await layout('follow', { want: ['bar', 'stats', 'camChip'] });
  if (followed || (await cam()).mode === 'follow') {
    let o1 = JSON.parse(await ev('JSON.stringify(acweb.camApi.orbit())'));
    await touch('start', [[cx - 30, cy], [cx + 30, cy]]);
    for (let i = 1; i <= 10; i++) { await touch('move', [[cx - 30 - 9 * i, cy], [cx + 30 + 9 * i, cy]]); await sleep(16); }
    await touch('end', []);
    await sleep(400); await frames(4);
    let o2 = JSON.parse(await ev('JSON.stringify(acweb.camApi.orbit())'));
    check('follow: a pinch out comes closer', o2.dist < o1.dist * 0.8, { from: r3(o1.dist), to: r3(o2.dist) });
    await touch('start', [[cx - 120, cy], [cx + 120, cy]]);
    for (let i = 1; i <= 10; i++) { await touch('move', [[cx - 120 + 9 * i, cy], [cx + 120 - 9 * i, cy]]); await sleep(16); }
    await touch('end', []);
    await sleep(400); await frames(4);
    const o3 = JSON.parse(await ev('JSON.stringify(acweb.camApi.orbit())'));
    check('follow: a pinch in goes further', o3.dist > o2.dist * 1.25, { from: r3(o2.dist), to: r3(o3.dist) });
    o1 = o3;
    await touch('start', [[cx, cy]]);
    for (let i = 1; i <= 8; i++) { await touch('move', [[cx + 12 * i, cy]]); await sleep(16); }
    await touch('end', []);
    await sleep(300); await frames(4);
    o2 = JSON.parse(await ev('JSON.stringify(acweb.camApi.orbit())'));
    check('follow: one finger dragged orbits', Math.abs(wrap(o2.yaw - o1.yaw)) > 0.25, { dYaw: r3(wrap(o2.yaw - o1.yaw)) });
    await shot('follow-orbit');
  }
  await doubleTap(Math.round(rect.x + rect.w - 40), Math.round(rect.y + rect.h * 0.45));
  c = await cam();
  check('a double-tap gives the camera back', c.mode === 'auto', { mode: c.mode });
  await ev('Module._acweb_speed(' + 'acweb.speed' + '), 1');

  // ---- to the result, with the camera in use -----------------------------------------------------------------
  if (!args['no-end']) {
    await doubleTap(cx, cy + 60);
    await ev('Module._acweb_speed(8), 1');
    await waitFor('!!acweb.result || Module._acweb_gametime() > ' + Number(args['end-by'] || 400), 'the result', Number(args['end-by'] || 400));
    const res = JSON.parse(await ev('JSON.stringify({ result: acweb.result, duel: acweb.duel, t: Module._acweb_gametime(), stayed: acweb.stayed })'));
    check('the duel ends with a result and the battlefield stays', !!res.result && res.stayed === true, res);
    await sleep(600); await frames(4);
    await layout('result', { want: ['bar', 'result'] });
    await waitFor('document.getElementById("result").classList.contains("mini")', 'the result card', 20);
    await sleep(900); await frames(4);
    await layout('result-card-free', { want: ['bar', 'result', 'camChip'] });
    await ev('acweb.camApi.followNext(1), 1');
    await sleep(1500); await frames(4);
    await layout('result-card-follow', { want: ['bar', 'result', 'camChip'] });
    await ev('acweb.camApi.showHelp(), 1');
    await frames(4);
    await layout('result-card-help', { want: ['bar', 'result', 'camChip', 'camHelp'] });
  }
  const exc = await ev('1') && fs.readFileSync(path.join(out, 'console.log'), 'utf8').split('\n').filter((l) => l.startsWith('[exception]'));
  check('no page exception', exc.length === 0, { first: (exc[0] || '').slice(0, 200) });
} catch (e) {
  if (!(e && e.done)) {
    error = String(e && e.stack || e);
    console.error('phonecam: ' + error);
    try { await shot('error'); } catch (x) { /* gone */ }
  }
}
fs.writeFileSync(path.join(out, 'phonecam.json'), JSON.stringify({ url, mobile: [W, H, DPR], checks, shots, error, seconds: (Date.now() - t0) / 1000 }, null, 1));
console.log('phonecam: ' + (checks.length - failed) + ' of ' + checks.length + ' checks passed' + (error ? '; ERROR' : '') + '; ' + ((Date.now() - t0) / 1000).toFixed(1) + ' s; ' + out);
cleanup();
process.exit(failed || error ? 1 : 0);
