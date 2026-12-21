#!/usr/bin/env node
// Test of the duel page's free camera (web/accam.js): drives real key, mouse, wheel and touch events and a synthetic
// gamepad (a navigator.getGamepads shim) in a headless browser, checks what the camera did, saves before/after views,
// then plays the duel to its end with the free camera in use and checks the outcome (the camera is watch-only).
//
//   node camtest.mjs --site <built duel dir> --out <dir> [--browser chrome|firefox] [--playwright <dir with
//        node_modules/playwright-core>] [--browsers <PLAYWRIGHT_BROWSERS_PATH>] [--seed 1001] [--res 1280x720]
//        [--expect-winner 1] [--expect-seconds 280.4] [--no-end] [--chrome <binary>] [--angle gl-egl]
//        [--state-at 250] [--plain]
//
// --state-at T: freeze at game time T (in the play-to-the-end part) and write every object's position and shield to
// state.json. --plain: no camera and no input at all, only the seeks, the state and the end: the reference run to
// compare state.json with (cmp): the same file = the free camera changed nothing in the game.
//
// chrome: the DevTools protocol, no npm dependencies (as capture.mjs). firefox: playwright-core (--playwright).
// Out: <out>/NN-<name>.png, camtest.json (every check with its numbers), console.log. Exit 1 if a check failed.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { createRequire } from 'node:module';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const k = process.argv[i].replace(/^--/, '');
  if (['no-end', 'plain'].includes(k)) args[k] = true; else args[k] = process.argv[++i];
}
if (!args.site || !args.out) { console.error('usage: camtest.mjs --site <dir> --out <dir> [options] (see the header)'); process.exit(2); }
const browser = args.browser || 'chrome';
const seed = Number(args.seed || 1001);
const [resW, resH] = (args.res || '1280x720').split('x').map(Number);
const out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });
const plain = !!args.plain;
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
const url = 'http://127.0.0.1:' + server.address().port + '/?seed=' + seed + (args.query ? '&' + args.query : '');

// Before any page script: the synthetic gamepad (window.__pad: null or {axes, buttons: [0..1], mapping}).
// The engine is reached as window.Module (a top-level var of the page).
const INIT = `
  window.__pad = null;
  (function () {
    const get = function () {
      const p = window.__pad;
      if (!p) return [null, null, null, null];
      return [{ id: 'camtest pad', index: 0, connected: true, mapping: p.mapping === undefined ? 'standard' : p.mapping, axes: p.axes,
                timestamp: performance.now(), buttons: p.buttons.map(function (v) { return { pressed: v > 0.5, touched: v > 0, value: v }; }) }, null, null, null];
    };
    try { Object.defineProperty(Navigator.prototype, 'getGamepads', { configurable: true, writable: true, value: get }); } catch (e) { /* next */ }
    try { Object.defineProperty(navigator, 'getGamepads', { configurable: true, writable: true, value: get }); } catch (e) { /* the prototype's */ }
  })();`;

// ---- drivers: evaluate(expr), key(type, code), mouse(type, x, y, button), wheel(x, y, dy), shot(file, clip) ------
const KEYS = { Tab: ['Tab', 9], KeyW: ['w', 87], KeyA: ['a', 65], KeyS: ['s', 83], KeyD: ['d', 68], KeyQ: ['q', 81], KeyE: ['e', 69], KeyF: ['f', 70],
               Space: [' ', 32], ShiftLeft: ['Shift', 16], ArrowUp: ['ArrowUp', 38], ArrowDown: ['ArrowDown', 40], ArrowLeft: ['ArrowLeft', 37],
               ArrowRight: ['ArrowRight', 39], Slash: ['?', 191], KeyP: ['p', 80], Enter: ['Enter', 13] };
let drv, closeAll = () => {};
if (browser === 'chrome') {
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
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'accam-'));
  const chrome = spawn(findChrome(), [...(process.env.CHROME_SANDBOX === '1' ? [] : ['--no-sandbox']), '--headless=new', '--remote-debugging-port=0',
    '--user-data-dir=' + profile, '--no-first-run', '--window-size=' + resW + ',' + (resH + 120), '--hide-scrollbars', '--mute-audio',
    '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=' + angle, ...(angle === 'swiftshader' ? ['--enable-unsafe-swiftshader'] : ['--use-gl=angle']),
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  closeAll = () => { try { chrome.kill('SIGKILL'); } catch (e) { /* gone */ } try { fs.rmSync(profile, { recursive: true, force: true }); } catch (e) { /* ignore */ } };
  const wsUrl = await new Promise((resolve, reject) => {
    let buf = '';
    chrome.stderr.on('data', (d) => { buf += d; const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf); if (m) resolve(m[1]); });
    setTimeout(() => reject(new Error('Chrome did not start: ' + buf.slice(-300))), 30000);
  });
  const ws = new WebSocket(wsUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = () => j(new Error('DevTools socket failed')); });
  let nextId = 1;
  const pending = new Map();
  ws.onmessage = (ev) => {
    const msg = JSON.parse(ev.data);
    if (msg.id && pending.has(msg.id)) { const p = pending.get(msg.id); pending.delete(msg.id); if (msg.error) p.reject(new Error(msg.error.message)); else p.resolve(msg.result); }
    else if (msg.method === 'Runtime.consoleAPICalled') consoleLog.write(msg.params.args.map((a) => (a.value !== undefined ? String(a.value) : a.description || '')).join(' ') + '\n');
    else if (msg.method === 'Runtime.exceptionThrown') consoleLog.write('[exception] ' + JSON.stringify(msg.params.exceptionDetails).slice(0, 600) + '\n');
  };
  const send = (method, params = {}, sessionId) => new Promise((resolve, reject) => { const id = nextId++; pending.set(id, { resolve, reject }); ws.send(JSON.stringify({ id, method, params, sessionId })); });
  const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const cdp = (method, params) => send(method, params, sessionId);
  await cdp('Page.enable'); await cdp('Runtime.enable');
  await cdp('Emulation.setDeviceMetricsOverride', { width: resW, height: resH + 120, deviceScaleFactor: 1, mobile: false });
  await cdp('Page.addScriptToEvaluateOnNewDocument', { source: INIT });
  let buttons = 0;
  drv = {
    name: 'chrome (DevTools protocol)',
    goto: (u) => cdp('Page.navigate', { url: u }),
    evaluate: async (expression) => {
      const r = await cdp('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
      if (r.exceptionDetails) throw new Error('page: ' + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
      return r.result.value;
    },
    key: (type, code) => cdp('Input.dispatchKeyEvent', { type: type === 'down' ? 'rawKeyDown' : 'keyUp', code, key: KEYS[code][0], windowsVirtualKeyCode: KEYS[code][1],
                                                         modifiers: code === 'Slash' ? 8 : 0 }),
    mouse: (type, x, y, button = 'left') => {
      if (type === 'down') buttons |= 1; else if (type === 'up') buttons &= ~1;
      return cdp('Input.dispatchMouseEvent', { type: { down: 'mousePressed', up: 'mouseReleased', move: 'mouseMoved' }[type], x, y,
                                               button: type === 'move' ? (buttons ? 'left' : 'none') : button, buttons: type === 'up' ? 0 : buttons, clickCount: type === 'move' ? 0 : 1 });
    },
    wheel: (x, y, dy) => cdp('Input.dispatchMouseEvent', { type: 'mouseWheel', x, y, deltaX: 0, deltaY: dy }),
    touch: async (type, points) => {
      await cdp('Input.dispatchTouchEvent', { type: { start: 'touchStart', move: 'touchMove', end: 'touchEnd' }[type], touchPoints: points.map((p, i) => ({ x: p[0], y: p[1], id: i + 1 })) });
    },
    shot: async (file, clip) => { const png = await cdp('Page.captureScreenshot', { format: 'png', clip: Object.assign({ scale: 1 }, clip) }); fs.writeFileSync(file, Buffer.from(png.data, 'base64')); },
  };
} else {
  const require = createRequire(path.join(path.resolve(args.playwright || '.'), 'x.js'));
  if (args.browsers) process.env.PLAYWRIGHT_BROWSERS_PATH = path.resolve(args.browsers);
  const pw = require('playwright-core');
  const b = await pw.firefox.launch({ headless: true, firefoxUserPrefs: { 'webgl.force-enabled': true, 'layers.acceleration.force-enabled': true, 'dom.gamepad.enabled': true } });
  const ctx = await b.newContext({ viewport: { width: resW, height: resH + 120 }, deviceScaleFactor: 1 });
  await ctx.addInitScript(INIT);
  const page = await ctx.newPage();
  page.on('console', (m) => consoleLog.write(m.text() + '\n'));
  page.on('pageerror', (e) => consoleLog.write('[exception] ' + e.message + '\n'));
  closeAll = () => { b.close().catch(() => {}); };
  drv = {
    name: 'firefox ' + b.version() + ' (playwright-core)',
    goto: (u) => page.goto(u),
    evaluate: (expression) => page.evaluate(expression),
    key: (type, code) => (type === 'down' ? page.keyboard.down(code === 'Slash' ? '?' : code) : page.keyboard.up(code === 'Slash' ? '?' : code)),
    mouse: (type, x, y) => (type === 'move' ? page.mouse.move(x, y) : type === 'down' ? page.mouse.down() : page.mouse.up()),
    wheel: async (x, y, dy) => { await page.mouse.move(x, y); await page.mouse.wheel(0, dy); },
    touch: null,
    shot: (file, clip) => page.screenshot({ path: file, clip }),
  };
}
let finished = false;
function cleanup() { if (finished) return; finished = true; closeAll(); server.close(); }
process.on('exit', cleanup);
process.on('SIGINT', () => { cleanup(); process.exit(130); });
process.on('SIGTERM', () => { cleanup(); process.exit(143); });

// ---- helpers --------------------------------------------------------------------------------------------------
const ev = drv.evaluate;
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
const engineCam = async () => JSON.parse(await ev('Module._acweb_camera_get(), JSON.stringify(Module.acwebCam)'));
const gameTime = () => ev('Module._acweb_gametime()');
const pad = (axes, buttons, mapping) => ev('window.__pad = ' + JSON.stringify(axes ? { axes, buttons: buttons || new Array(17).fill(0), mapping } : null) + '; 1');
const btn = (i, v = 1) => { const b = new Array(17).fill(0); b[i] = v; return b; };
const sub = (a, b) => a.map((x, i) => x - b[i]);
const dot = (a, b) => a.reduce((s, x, i) => s + x * b[i], 0);
const len = (a) => Math.hypot(...a);
const dirOf = (c) => { const k = Math.cos(c.pitch); return [Math.sin(c.yaw) * k, Math.sin(c.pitch), Math.cos(c.yaw) * k]; };
const rightOf = (c) => [Math.cos(c.yaw), 0, -Math.sin(c.yaw)];
const wrap = (x) => Math.atan2(Math.sin(x), Math.cos(x));
const unit = (a) => a.map((x) => x / (len(a) || 1));
const r3 = (x) => (typeof x === 'number' ? Math.round(x * 1000) / 1000 : Array.isArray(x) ? x.map(r3) : x);
const checks = [];
let failed = 0, shotNo = 0;
function check(name, ok, data) {
  checks.push({ name, ok: !!ok, data: r3(data) });
  if (!ok) failed++;
  console.log((ok ? '  ok   ' : '  FAIL ') + name + (data !== undefined ? '  ' + JSON.stringify(r3(data)) : ''));
}
let rect;
async function shot(name) {
  await frames(3);
  const file = String(++shotNo).padStart(2, '0') + '-' + name + '.png';
  await drv.shot(path.join(out, file), rect);
  return file;
}
// Hold keys for ms; returns the camera before and after (after the velocity has died down).
async function hold(codes, ms) {
  const a = await cam();
  for (const c of codes) await drv.key('down', c);
  await sleep(ms);
  for (const c of codes) await drv.key('up', c);
  await sleep(700);
  return [a, await cam()];
}
async function tap(code) { await drv.key('down', code); await sleep(40); await drv.key('up', code); await sleep(120); }

// ---- the run --------------------------------------------------------------------------------------------------
const t0 = Date.now();
console.log('camtest: ' + drv.name + ', ' + url + ' -> ' + out);
await drv.goto(url);
await waitFor('!!(window.acweb && acweb.levelLoaded && window.Module && Module._acweb_gametime)', 'the level to load', 240);
const info = JSON.parse(await ev('JSON.stringify({ renderer: acweb.renderer, quality: acweb.quality, size: acweb.size, speed: acweb.speed, commit: (window.ACWEB_BUILD || {}).commit, dirty: (window.ACWEB_BUILD || {}).dirty, cam: !!acweb.camApi, ua: navigator.userAgent })'));
console.log('camtest: renderer ' + info.renderer + ', quality ' + info.quality + ', ' + info.size + ', loaded after ' + ((Date.now() - t0) / 1000).toFixed(1) + ' s');
rect = JSON.parse(await ev('(function () { var r = document.getElementById("canvas").getBoundingClientRect(); return JSON.stringify({ x: r.x, y: r.y, width: r.width, height: r.height }); })()'));
const cx = rect.x + rect.width / 2, cy = rect.y + rect.height / 2;
if (plain && !info.cam) console.log('  info  a page without the free camera (an older build): reference run');
else check('the page has the free camera', info.cam, { button: await ev('(document.getElementById("cam") || {}).textContent || ""') });
await drv.mouse('move', cx, cy);
await drv.mouse('down', cx, cy); await drv.mouse('up', cx, cy);          // a click on the canvas: focus (no camera yet)

// Seek to the first shooters' march (seed 1001: they leave at ~88 game-s, first firefight at 95-104).
const seekTo = async (t) => { await ev('Module._acweb_speed(8), 1'); await waitFor('acweb.result != null || Module._acweb_gametime() >= ' + t, 'game time ' + t); await ev('Module._acweb_speed(acweb.speed), 1'); };
await seekTo(Number(args.start || 94));
if (!plain) {
// The camera flies in real time whatever the game's speed: run the game slowly during the checks, so that the
// first firefight is still on for F and the duel doesn't end under them.
await ev('Module._acweb_speed(0.25), 1');

// 1. automatic: movement keys do nothing, the director keeps the camera
await shot('director');
let c = await cam();
await drv.key('down', 'KeyW'); await sleep(300); await drv.key('up', 'KeyW');
check('auto: W does not take the camera', (await cam()).mode === 'auto' && (await cam()).frames === 0, { mode: c.mode });

// 2. Tab: the free camera starts exactly on the director's view. Frozen for the comparison (the director's view moves).
await ev('Module._acweb_freeze(1), 1'); await frames(3);
const before = await engineCam();
const fileBefore = await shot('takeover-before');
await tap('Tab');
await frames(3);
c = await cam();
const after = await engineCam();
const fileAfter = await shot('takeover-after');
check('Tab takes the camera', c.mode === 'free', { mode: c.mode, chip: await ev('document.getElementById("camChip").textContent'), button: await ev('document.getElementById("cam").textContent') });
// (the look-at point may slide along the view line: only the sound's ear and the depth of field hang on its distance)
const dirB = unit(sub(before.slice(3), before.slice(0, 3))), dirA = unit(sub(after.slice(3), after.slice(0, 3)));
const turned = Math.acos(Math.min(1, dot(dirA, dirB))) * 180 / Math.PI;
check('no jump at the take-over (engine view before vs after: eye in metres, direction in degrees)', len(sub(before.slice(0, 3), after.slice(0, 3))) < 0.01 && turned < 0.05,
      { eyeMoved: len(sub(before.slice(0, 3), after.slice(0, 3))), turnedDeg: turned, startView: c.start, before, after, files: [fileBefore, fileAfter] });
check('the controls show at the take-over', await ev('document.getElementById("camHelp").classList.contains("shown")'), { text: (await ev('document.getElementById("camHelp").textContent')).slice(0, 80) });
await ev('Module._acweb_freeze(0), 1');

// 3. keys: W A S D, arrows, Q/E, Shift/Space
let [a, b] = await hold(['KeyW'], 1000);
let d = sub(b.pos, a.pos);
check('W flies along the view', dot(d, dirOf(a)) / (len(d) || 1) > 0.97 && len(d) > 8, { moved: len(d), along: dot(d, dirOf(a)) / (len(d) || 1), speed: a.speed });
await shot('after-W');
for (const [codes, axis, sign, label] of [[['KeyS'], 'f', -1, 'S back'], [['KeyD'], 'r', 1, 'D right'], [['KeyA'], 'r', -1, 'A left'], [['ArrowUp'], 'f', 1, 'ArrowUp forward'],
     [['ArrowDown'], 'f', -1, 'ArrowDown back'], [['ArrowRight'], 'r', 1, 'ArrowRight right'], [['ArrowLeft'], 'r', -1, 'ArrowLeft left'],
     [['KeyE'], 'u', 1, 'E up'], [['Space'], 'u', 1, 'Space up'], [['KeyQ'], 'u', -1, 'Q down'], [['ShiftLeft'], 'u', -1, 'Shift down']]) {
  if (axis === 'u' && sign < 0) await hold(['KeyE'], 500);            // room to go down
  [a, b] = await hold(codes, 450);
  d = sub(b.pos, a.pos);
  const basis = axis === 'f' ? dirOf(a) : axis === 'r' ? rightOf(a) : [0, 1, 0];
  check(label, sign * dot(d, basis) > 3 && sign * dot(d, basis) / len(d) > 0.9, { moved: len(d), along: sign * dot(d, basis) });
}

// 3b. F: the nearest fight (the first shooters meet at 95-104 game-s on seed 1001; the game runs slowly meanwhile)
await waitFor('Module._acweb_gametime() >= ' + Number(args.fight || 98.5), 'the first fight', 120);
await tap('KeyF');
await sleep(1800);
b = await cam();
let fights = JSON.parse(await ev('JSON.stringify(Module.acwebFights || [])'));
if (b.lastFight) {
  const to = sub([b.lastFight[0], b.lastFight[1] + 1.5, b.lastFight[2]], b.pos);
  const ang = Math.acos(Math.min(1, dot(to, dirOf(b)) / len(to))) * 180 / Math.PI;
  check('F centres the nearest fight', ang < 3 && len(to) > 15 && len(to) < 80 && b.focuses === 1 && b.lastFight[3] > 0, { gameTime: await gameTime(), fights: fights.length, fight: b.lastFight, distance: len(to), offCentreDeg: ang });
} else check('F centres the nearest fight', false, { fights });
await shot('focus-fight');

// 4. mouse: drag looks; the wheel sets the speed; a click asks for the pointer
a = await cam();
await drv.mouse('move', cx, cy); await drv.mouse('down', cx, cy);
for (let i = 1; i <= 10; i++) { await drv.mouse('move', cx + 20 * i, cy - 8 * i); await sleep(16); }
await drv.mouse('up', cx + 200, cy - 80);
await frames(4);
b = await cam();
check('mouse drag right/up turns right and looks up', Math.abs((wrap(b.yaw - a.yaw)) - 200 * 0.0026) < 0.08 && Math.abs((b.pitch - a.pitch) - 80 * 0.0026) < 0.05 && len(sub(b.pos, a.pos)) < 0.5,
      { dYaw: wrap(b.yaw - a.yaw), wantYaw: 0.52, dPitch: b.pitch - a.pitch, wantPitch: 0.208 });
await shot('after-drag');
for (let i = 0; i < 3; i++) { await drv.wheel(cx, cy, -100); await sleep(60); }
b = await cam();
check('wheel up = faster', Math.abs(b.speed / a.speed - 1.728) < 0.02, { from: a.speed, to: b.speed });
for (let i = 0; i < 3; i++) { await drv.wheel(cx, cy, 100); await sleep(60); }
check('wheel down = slower', Math.abs((await cam()).speed - a.speed) < 0.01, { speed: (await cam()).speed });
await drv.mouse('move', cx, cy); await drv.mouse('down', cx, cy); await sleep(40); await drv.mouse('up', cx, cy);
await sleep(400);
const locked = (await cam()).locked;
checks.push({ name: 'click captures the pointer (info: headless browsers may refuse)', ok: true, data: { locked } });
console.log('  info  pointer lock after a click: ' + locked);
if (locked) { await ev('document.exitPointerLock(), 1'); await sleep(200); }

// 5. limits: the ground, the ceiling, the map's edge
await ev('acweb.camApi.setSpeed(60, true), 1');
await ev('acweb.camApi.state.pitch = -0.3, 1');
[a, b] = await hold(['KeyQ'], 2500);
let ground = await ev('Module._acweb_ground(' + b.pos[0] + ',' + b.pos[2] + ')');
check('Q held: stops above the ground', b.pos[1] - ground > 1.55 && b.pos[1] - ground < 6, { height: b.pos[1], ground, above: b.pos[1] - ground });
await shot('at-the-ground');
[a, b] = await hold(['KeyW'], 1500);       // along the ground: never under it
ground = await ev('Module._acweb_ground(' + b.pos[0] + ',' + b.pos[2] + ')');
check('skimming the ground stays above it', b.pos[1] - ground > 1.55, { above: b.pos[1] - ground });
await ev('acweb.camApi.setSpeed(240, true), 1');
[a, b] = await hold(['KeyE'], 2500);
check('E held: stops at the ceiling', b.pos[1] <= 220.01 && b.pos[1] > 150, { height: b.pos[1] });
const bounds = await ev('Module._acweb_bounds()');
// level the view, then fly out: W for a long while
await ev('acweb.camApi.state.pitch = 0, 1');
[a, b] = await hold(['KeyW'], 7000);
const lim = bounds - 6;
check('W held: stops inside the map', Math.max(Math.abs(b.pos[0]), Math.abs(b.pos[2])) <= lim + 0.01 && Math.max(Math.abs(b.pos[0]), Math.abs(b.pos[2])) > lim - 1,
      { pos: b.pos, halfSide: bounds, limit: lim });
await shot('at-the-edge');

// 7. ? brings the controls back, and hides them
await ev('acweb.camApi.hideHelp(true), 1');
await tap('Slash');
const shown = await ev('document.getElementById("camHelp").classList.contains("shown")');
await shot('help');
await tap('Slash'); await sleep(900);
check('? shows the controls, ? again hides them', shown && !(await ev('document.getElementById("camHelp").classList.contains("shown")')), {});

// 8. gamepad (standard mapping): sticks, triggers, dead zone, A = toggle, Y = fight, bumpers = speed
await ev('acweb.camApi.setSpeed(22, true), 1');
await tap('KeyF'); await sleep(1800);        // back from the map's corner
await ev('acweb.camApi.state.focuses = 1, 1');
await pad([0, 0, 0, 0]); await sleep(300);
check('gamepad seen', (await cam()).pad === 'camtest pad', { pad: (await cam()).pad });
const padHold = async (axes, buttons, ms) => { const p = await cam(); await pad(axes, buttons); await sleep(ms); await pad([0, 0, 0, 0]); await sleep(700); return [p, await cam()]; };
[a, b] = await padHold([0, -1, 0, 0], null, 600);
d = sub(b.pos, a.pos);
check('left stick up flies forward', dot(d, dirOf(a)) > 5 && dot(d, dirOf(a)) / len(d) > 0.97, { moved: len(d) });
[a, b] = await padHold([1, 0, 0, 0], null, 600);
d = sub(b.pos, a.pos);
check('left stick right strafes right', dot(d, rightOf(a)) > 5 && dot(d, rightOf(a)) / len(d) > 0.97, { moved: len(d) });
[a, b] = await padHold([0, 0, 1, 0], null, 500);
check('right stick right turns right', wrap(b.yaw - a.yaw) > 0.8 && wrap(b.yaw - a.yaw) < 1.6 && len(sub(b.pos, a.pos)) < 0.5, { dYaw: wrap(b.yaw - a.yaw) });
[a, b] = await padHold([0, 0, 0, -0.8], null, 400);
check('right stick up looks up', b.pitch - a.pitch > 0.2, { dPitch: b.pitch - a.pitch });
[a, b] = await padHold([0.12, -0.12, 0.1, 0.1], null, 600);
check('inside the dead zone nothing moves', len(sub(b.pos, a.pos)) < 0.01 && Math.abs(wrap(b.yaw - a.yaw)) < 1e-6 && Math.abs(b.pitch - a.pitch) < 1e-6, { moved: len(sub(b.pos, a.pos)) });
[a, b] = await padHold([0, 0, 0, 0], btn(7), 500);
check('right trigger goes up', b.pos[1] - a.pos[1] > 4, { up: b.pos[1] - a.pos[1] });
[a, b] = await padHold([0, 0, 0, 0], btn(6, 0.5), 500);
check('left trigger (half) goes down, slower', a.pos[1] - b.pos[1] > 1.5 && a.pos[1] - b.pos[1] < 9, { down: a.pos[1] - b.pos[1] });
[a, b] = await padHold([0, 0, 0, 0], btn(5), 150);
check('RB = faster', b.speed > a.speed * 1.4, { from: a.speed, to: b.speed });
[a, b] = await padHold([0, 0, 0, 0], btn(4), 150);
check('LB = slower', Math.abs(b.speed - 22) < 0.01, { speed: b.speed });
[a, b] = await padHold([0, 0, 0, 0], btn(3), 150);
check('Y = fight', b.focuses === a.focuses + 1, { focuses: b.focuses });
await sleep(1200);
// a non-standard pad (Firefox on Linux: right stick on axes 3/4, triggers on axes 2/5 resting at -1)
[a, b] = await (async () => { const p = await cam(); await pad([0, 0, 0, 1, 0, 0], null, ''); await sleep(500); await pad([0, 0, 0, 0, 0, 0], null, ''); await sleep(600); return [p, await cam()]; })();
check('non-standard pad: axis 3 turns, untouched trigger axes (0) do not move it', wrap(b.yaw - a.yaw) > 0.8 && Math.abs(b.pos[1] - a.pos[1]) < 0.05, { dYaw: wrap(b.yaw - a.yaw), dy: b.pos[1] - a.pos[1] });
[a, b] = await (async () => { const p = await cam(); await pad([0, 0, -1, 0, 0, 1], null, ''); await sleep(500); await pad([0, 0, -1, 0, 0, -1], null, ''); await sleep(600); return [p, await cam()]; })();
check('non-standard pad: trigger axis 5 goes up', b.pos[1] - a.pos[1] > 4, { up: b.pos[1] - a.pos[1] });
await pad([0, 0, 0, 0]); await sleep(200);

// 9. giving the camera back: A on the pad, Tab; the director then glides (no cut) from the free view to its shot
[a, b] = await padHold([0, 0, 0, 0], btn(0), 120);
check('A gives the camera back', b.mode === 'auto' && a.mode === 'free', { mode: b.mode, button: await ev('document.getElementById("cam").textContent') });
[a, b] = await padHold([0, 0, 0, 0], btn(0), 120);
check('A takes it again', b.mode === 'free', { mode: b.mode });
await hold(['KeyE', 'KeyS'], 900);          // somewhere the director is not
await shot('handback-before');
const freeEye = (await cam()).pos;
await drv.key('down', 'Tab'); await drv.key('up', 'Tab');
await frames(2);
const e1 = await engineCam();
check('Tab gives it back', (await cam()).mode === 'auto', {});
await sleep(2500);
const e2 = await engineCam();
check('the director glides away from the free view (no cut)', len(sub(e1.slice(0, 3), freeEye)) < 0.25 * len(sub(e2.slice(0, 3), freeEye)) && len(sub(e2.slice(0, 3), freeEye)) > 2,
      { metresFromFreeViewAfter2Frames: len(sub(e1.slice(0, 3), freeEye)), after2500ms: len(sub(e2.slice(0, 3), freeEye)) });
await shot('handback-after');
await pad(null);
// the bar's button
await ev('document.getElementById("cam").click(), 1'); await sleep(200);
check('the bar\'s button takes the camera', (await cam()).mode === 'free' && await ev('document.getElementById("cam").textContent') === 'Camera: free', {});

// 10. touch (Chrome only): one finger looks, two fingers fly, a double-tap toggles
if (drv.touch && browser === 'chrome') {
  a = await cam();
  await drv.touch('start', [[cx, cy]]);
  for (let i = 1; i <= 8; i++) { await drv.touch('move', [[cx - 15 * i, cy]]); await sleep(16); }
  await drv.touch('end', []);
  await frames(4);
  b = await cam();
  check('touch: one finger dragged left turns left', wrap(b.yaw - a.yaw) < -0.3 && b.touch, { dYaw: wrap(b.yaw - a.yaw) });
  a = b;
  await drv.touch('start', [[cx - 40, cy], [cx + 40, cy]]);
  for (let i = 1; i <= 6; i++) { await drv.touch('move', [[cx - 40, cy - 20 * i], [cx + 40, cy - 20 * i]]); await sleep(16); }
  await sleep(500);
  await drv.touch('end', []);
  await sleep(600);
  b = await cam();
  d = sub(b.pos, a.pos);
  check('touch: two fingers dragged up fly forward', dot(d, dirOf(a)) > 4, { moved: len(d) });
  for (let i = 0; i < 2; i++) { await drv.touch('start', [[cx, cy]]); await sleep(40); await drv.touch('end', []); await sleep(90); }
  await sleep(200);
  check('touch: a double-tap gives the camera back', (await cam()).mode === 'auto', {});
  for (let i = 0; i < 2; i++) { await drv.touch('start', [[cx, cy]]); await sleep(40); await drv.touch('end', []); await sleep(90); }
  await sleep(200);
  check('touch: a double-tap takes it', (await cam()).mode === 'free', {});
}

// 11. frame rate, free camera vs director (the same stretch of game can't be had twice in one run: an indication only)
const fpsOver = (ms) => ev('new Promise(function (r) { var n = 0, t0 = performance.now(); (function f(t) { n++; if (t - t0 >= ' + ms + ') r(Math.round(n * 10000 / (t - t0)) / 10); else requestAnimationFrame(f); })(t0); })');
await ev('Module._acweb_speed(acweb.speed), 1');
if ((await cam()).mode !== 'free') await tap('Tab');
const fpsFree = await fpsOver(3000);
await tap('Tab');
const fpsAuto = await fpsOver(3000);
checks.push({ name: 'frame rate (info)', ok: true, data: { free: fpsFree, director: fpsAuto } });
console.log('  info  fps free ' + fpsFree + ', director ' + fpsAuto);

}

// 12. play to the end with the free camera flying around (keys, mouse and pad all the way): the same duel
let end = null, stateFile = null;
if (!args['no-end']) {
  if (!plain) await tap('Tab');
  if (args['state-at']) await ev('acweb.frozenAt = null, Module._acweb_freeze_at(' + Number(args['state-at']) + '), 1');
  await ev('Module._acweb_speed(8), 1');
  if (!plain) await pad([0.4, -0.7, 0.35, 0]);
  let k = 0;
  const deadline = Date.now() + 400000;
  while (!(await ev('acweb.result != null')) && Date.now() < deadline) {
    if (args['state-at'] && !stateFile && await ev('acweb.frozenAt != null')) {
      stateFile = path.join(out, 'state.json');
      const objs = JSON.parse(await ev('Module._acweb_objects(), JSON.stringify(Module.acwebObjects)'));
      fs.writeFileSync(stateFile, JSON.stringify({ t: await ev('acweb.frozenAt'), objects: objs }, null, 1));
      console.log('  info  state at game time ' + (await ev('acweb.frozenAt')) + ': ' + objs.length + ' objects -> state.json');
      await ev('acweb.frozenAt = null, Module._acweb_freeze(0), 1');
    }
    if (plain) { await sleep(250); continue; }
    const code = ['KeyW', 'KeyD', 'KeyE', 'KeyA', 'KeyS', 'KeyQ', 'KeyF', 'KeyP', 'Enter', 'Space'][k++ % 10];
    await drv.key('down', code); await sleep(250); await drv.key('up', code);
    await drv.mouse('move', cx + 100 * Math.sin(k), cy + 60 * Math.cos(k));
    if (k % 7 === 0) { await drv.mouse('down', cx, cy); await drv.mouse('move', cx + 30, cy + 10); await drv.mouse('up', cx + 30, cy + 10); }
  }
  await pad(null);
  await sleep(800);
  end = JSON.parse(await ev('JSON.stringify({ result: acweb.result, gameSeconds: acweb.gameSeconds, duel: acweb.duel, state: acweb.state, mode: (acweb.cam || {}).mode, frames: (acweb.cam || {}).frames })'));
  end.referee = (/CBRESULT.*/.exec(fs.readFileSync(path.join(out, 'console.log'), 'utf8')) || [''])[0];
  const wantW = Number(args['expect-winner'] || 1), wantT = Number(args['expect-seconds'] || 280.4);
  check('the duel ends as without the camera (seed ' + seed + ': team ' + wantW + ' by KO at ~' + wantT + ' game-s)',
        end.duel && end.duel.winner === wantW && Math.abs(end.gameSeconds - wantT) < 0.06 && (plain || end.frames > 500), end);
  const over = JSON.parse(await ev('(function () { var r = document.getElementById("result"), b = document.getElementById("replay"); var q = b && b.getBoundingClientRect();' +
    'return JSON.stringify({ shown: r.classList.contains("shown"), text: r.textContent.slice(0, 60), replayOnTop: !!b && document.elementFromPoint(q.x + q.width / 2, q.y + q.height / 2) === b }); })()'));
  check('the result overlay shows and its buttons are clickable', over.shown && over.replayOnTop, over);
  await shot('result');
}

const logText = fs.existsSync(path.join(out, 'console.log')) ? fs.readFileSync(path.join(out, 'console.log'), 'utf8') : '';
check('no engine control line in the log (ACCTL = a unit selected or driven)', !/ACCTL/.test(logText), { lines: logText.split('\n').length });
check('no page exception', !/\[exception\]/.test(logText), { first: (/\[exception\].*/.exec(logText) || [''])[0].slice(0, 200) });

const summary = { browser: drv.name, url, seed, res: resW + 'x' + resH, info, failed, checks, end, wallSeconds: Math.round((Date.now() - t0) / 100) / 10 };
fs.writeFileSync(path.join(out, 'camtest.json'), JSON.stringify(summary, null, 1));
console.log('camtest: ' + (checks.length - failed) + ' of ' + checks.length + ' checks passed; ' + summary.wallSeconds + ' s; ' + out);
consoleLog.end();
cleanup();
process.exit(failed ? 1 : 0);
