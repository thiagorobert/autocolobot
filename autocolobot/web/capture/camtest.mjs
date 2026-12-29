#!/usr/bin/env node
// Test of the duel page's free camera (web/accam.js): drives real key, mouse, wheel and touch events and a synthetic
// gamepad (a navigator.getGamepads shim) in a headless browser, checks what the camera did, saves before/after views,
// then plays the duel to its end with the free camera in use and checks the outcome (the camera is watch-only).
//
//   node camtest.mjs --site <built duel dir> --out <dir> [--browser chrome|firefox] [--playwright <dir with
//        node_modules/playwright-core>] [--browsers <PLAYWRIGHT_BROWSERS_PATH>] [--seed 1001] [--res 1280x720]
//        [--start 94] [--fight 98.5] [--slow 0.25] [--expect-winner 1] [--expect-seconds 280.4] [--expect-referee 249.3] [--no-end] [--chrome <binary>] [--angle gl-egl]
//        [--state-at 250] [--plain] [--no-storage] [--no-reload]
//
// --state-at T: freeze at game time T (in the play-to-the-end part) and write every object's position and shield to
// state.json. --plain: no camera and no input at all, only the seeks, the state and the end: the reference run to
// compare state.json with (cmp): the same file = the free camera changed nothing in the game.
// --no-storage: localStorage throws (a browser that blocks it): everything must work, nothing is remembered.
// --no-reload: skip the last part ("Replay this one" reloads the page; the camera's settings must come back).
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
  if (['no-end', 'plain', 'no-storage', 'no-reload'].includes(k)) args[k] = true; else args[k] = process.argv[++i];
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
// window.__pad2: a second device in slot 1 (the same fields plus id).
const INIT = `
  window.__pad = null; window.__pad2 = null;
  (function () {
    const make = function (p, index) {
      return p ? { id: p.id || 'camtest pad', index: index, connected: true, mapping: p.mapping === undefined ? 'standard' : p.mapping, axes: p.axes,
                   timestamp: performance.now(), buttons: p.buttons.map(function (v) { return { pressed: v > 0.5, touched: v > 0, value: v }; }) } : null;
    };
    const get = function () { return [make(window.__pad, 0), make(window.__pad2, 1), null, null]; };
    if (NO_STORAGE) { try { Object.defineProperty(window, 'localStorage', { configurable: true, get: function () { throw new DOMException('denied', 'SecurityError'); } }); } catch (e) { /* stays */ } }
    try { Object.defineProperty(Navigator.prototype, 'getGamepads', { configurable: true, writable: true, value: get }); } catch (e) { /* next */ }
    try { Object.defineProperty(navigator, 'getGamepads', { configurable: true, writable: true, value: get }); } catch (e) { /* the prototype's */ }
  })();`.replace('NO_STORAGE', args['no-storage'] ? 'true' : 'false');

// ---- drivers: evaluate(expr), key(type, code), mouse(type, x, y, button), wheel(x, y, dy), shot(file, clip) ------
const KEYS = { Tab: ['Tab', 9], KeyW: ['w', 87], KeyA: ['a', 65], KeyS: ['s', 83], KeyD: ['d', 68], KeyQ: ['q', 81], KeyE: ['e', 69], KeyF: ['f', 70],
               Space: [' ', 32], ShiftLeft: ['Shift', 16], ArrowUp: ['ArrowUp', 38], ArrowDown: ['ArrowDown', 40], ArrowLeft: ['ArrowLeft', 37],
               ArrowRight: ['ArrowRight', 39], Slash: ['?', 191], KeyP: ['p', 80], Enter: ['Enter', 13], KeyN: ['n', 78], KeyB: ['b', 66], Escape: ['Escape', 27],
               KeyC: ['c', 67], Minus: ['-', 189], Equal: ['=', 187] };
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
  const chrome = spawn(findChrome(), [...(process.env.CHROME_SANDBOX === '1' ? [] : ['--no-sandbox']), '--headless=new', '--password-store=basic', '--remote-debugging-port=0',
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
const pad = (axes, buttons, mapping, id) => ev('window.__pad = ' + JSON.stringify(axes ? { axes, buttons: buttons || new Array(17).fill(0), mapping, id } : null) + '; 1');
const pad2 = (axes, buttons, mapping, id) => ev('window.__pad2 = ' + JSON.stringify(axes ? { axes, buttons: buttons || new Array(17).fill(0), mapping, id } : null) + '; 1');
const orbit = async () => JSON.parse(await ev('JSON.stringify(acweb.camApi.orbit())'));
const unitNow = async (id) => JSON.parse(await ev('Module._acweb_unit(' + id + '), JSON.stringify(Module.acwebUnit)'));
const chipText = () => ev('document.getElementById("camChip").textContent');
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
await ev('Module._acweb_speed(' + Number(args.slow || 0.25) + '), 1');

// 1. automatic: movement keys do nothing, the director keeps the camera
await shot('director');
let c = await cam();
await drv.key('down', 'KeyW'); await sleep(300); await drv.key('up', 'KeyW');
check('auto: W does not take the camera', (await cam()).mode === 'auto' && (await cam()).frames === 0, { mode: c.mode });

// 2. Tab: the free camera starts exactly on the director's view. Frozen for the comparison (the director's view moves).
// (round 7) The director's view can still be moving for a few frames after the freeze (seen in Firefox: the first
// two readings differed). Read 3 frames after it, "before" was at times 2-3 cm and 0.1 degrees from where the camera
// stood when Tab came, and this check failed in some runs on the ground fight (one run in three on int6). So: wait
// until the view stands still (two readings 3 frames apart within 1 mm), then compare with the tolerances as before.
const stillView = async () => {
  await ev('Module._acweb_freeze(1), 1'); await frames(3);
  let v = await engineCam(), n = 0;
  for (; n < 60; n++) {
    await frames(3);
    const again = await engineCam();
    const moved = len(sub(again.slice(0, 3), v.slice(0, 3))) + len(sub(again.slice(3), v.slice(3)));
    v = again;
    if (moved < 0.001) break;
  }
  return [v, n];
};
const [before, stillAfter] = await stillView();
check('the director\'s view stands still once frozen (before the take-over)', stillAfter < 60, { readings: stillAfter + 1 });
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
      { eyeMoved: len(sub(before.slice(0, 3), after.slice(0, 3))), turnedDeg: turned, stillAfterReadings: stillAfter + 1, startView: c.start, before, after, files: [fileBefore, fileAfter] });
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

// 3c. follow a unit: a click on it, the orbit, the zoom, N / B, Esc (the camera is on the fight: units in view)
{
  // (round 7) The game is frozen for the click: a flyer crosses the screen between the reading of its place and the
  // click (three round trips to the browser; Firefox's take longer), and the click then met the builder behind it
  // (Firefox with the flyer duel's arguments failed here on every run). And the unit is one whose place the
  // page's own picker gives to it and to no other (pickAt: a click near two units goes to the nearer by its own
  // measure, not by pixels).
  await ev('Module._acweb_freeze(1), 1'); await frames(3);
  const list = JSON.parse(await ev('JSON.stringify(acweb.camApi.units())'));
  let onScreen = list.filter((u) => u[11] && u[8] > 0 && u[6] > 0.08 && u[6] < 0.92 && u[7] > 0.12 && u[7] < 0.88);
  const px = (u) => [rect.x + u[6] * rect.width, rect.y + u[7] * rect.height];
  // the most isolated one on the screen, so the click can only mean it
  const alone = (u) => Math.min(...list.filter((o) => o !== u && o[8] > 0).map((o) => len(sub(px(o), px(u)))), 1e9);
  onScreen.sort((x, y) => alone(y) - alone(x));
  const picks = JSON.parse(await ev('JSON.stringify(' + JSON.stringify(onScreen.map(px)) + '.map(function (p) { var u = acweb.camApi.pickAt(p[0], p[1]); return u ? u[0] : null; }))'));
  const own = onScreen.filter((u, i) => picks[i] === u[0]);
  check('a bot on the screen is the one the picker gives for its place', own.length > 0, { onScreen: onScreen.map((u, i) => [u[0], u[10], picks[i]]) });
  if (own.length) onScreen = own;
  const u0 = onScreen[0];
  check('units are listed with their place on the screen', list.length >= 4 && !!u0 && list.every((u) => typeof u[10] === 'string' && (u[2] === 1 || u[2] === 2)),
        { units: list.length, bots: list.filter((u) => u[11]).length, onScreen: onScreen.length, names: [...new Set(list.map((u) => u[10]))] });
  if (u0) {
    const beforeF = await engineCam();
    const [ux, uy] = px(u0);
    await drv.mouse('move', ux, uy); await drv.mouse('down', ux, uy); await sleep(40); await drv.mouse('up', ux, uy);
    await frames(2);
    const first = await engineCam();
    c = await cam();
    check('a click on a unit follows it', c.mode === 'follow' && c.follow && c.follow.id === u0[0], { clicked: u0.slice(0, 3).concat([u0[10]]), at: [ux, uy], follow: c.follow, chip: await chipText(), button: await ev('document.getElementById("cam").textContent') });
    check('the follow camera starts from the view it had (no cut)', len(sub(first.slice(0, 3), beforeF.slice(0, 3))) < 0.6, { eyeMovedIn2Frames: len(sub(first.slice(0, 3), beforeF.slice(0, 3))) });
    await ev('Module._acweb_freeze(0), 1');
    await sleep(1300);
    const track = async () => { const e = await engineCam(), un = await unitNow(c.follow.id), o = await orbit(); const t = [un[0], un[1] + 0.6, un[2]];
      return { off: len(sub(e.slice(3), t)), dist: len(sub(e.slice(0, 3), t)), eye: e.slice(0, 3), unit: un.slice(0, 3), orbit: o }; };
    const track2 = async (id) => { const e = await engineCam(), un = await unitNow(id), o = await orbit(); const t = [un[0], un[1] + 0.6, un[2]];
      return { off: len(sub(e.slice(3), t)), dist: len(sub(e.slice(0, 3), t)), orbit: o }; };
    let t1 = await track();
    check('the view is centred on the unit, at the follow distance', t1.off < 0.6 && t1.dist > 0.8 * t1.orbit.dist && t1.dist < 1.25 * t1.orbit.dist && !t1.orbit.blending, t1);
    check('the chip names the unit and its team', /Following (Blue|Red) \w+/.test(await chipText()), { chip: await chipText(), html: (await ev('document.getElementById("camChip").innerHTML')).slice(0, 160) });
    await shot('follow');
    // drag = orbit: the unit stays in the middle
    await drv.mouse('move', cx, cy); await drv.mouse('down', cx, cy);
    for (let i = 1; i <= 10; i++) { await drv.mouse('move', cx + 25 * i, cy + 6 * i); await sleep(16); }
    await drv.mouse('up', cx + 250, cy + 60);
    await sleep(400);
    let t2 = await track();
    check('drag orbits the unit (it stays centred, the distance stays)', Math.abs(wrap(t2.orbit.yaw - t1.orbit.yaw) - 250 * 0.0026) < 0.08 && t2.off < 0.6 && (await cam()).mode === 'follow',
          { dYaw: wrap(t2.orbit.yaw - t1.orbit.yaw), want: 0.65, dPitch: t2.orbit.pitch - t1.orbit.pitch, off: t2.off, dist: t2.dist });
    await shot('follow-orbit');
    for (let i = 0; i < 4; i++) { await drv.wheel(cx, cy, -100); await sleep(60); }
    await sleep(300);
    let t3 = await track();
    check('wheel up = closer', Math.abs(t3.orbit.dist / t2.orbit.dist - Math.pow(1.15, -4)) < 0.02, { from: t2.orbit.dist, to: t3.orbit.dist });
    await shot('follow-close');
    for (let i = 0; i < 9; i++) { await drv.wheel(cx, cy, 100); await sleep(60); }
    await sleep(300);
    let t4 = await track();
    check('wheel down = further', t4.orbit.dist > 1.9 * t3.orbit.dist, { to: t4.orbit.dist });
    [a, b] = await hold(['KeyW'], 500);
    const t5 = await track();
    check('W = closer, D = orbit (keys)', t5.orbit.dist < 0.6 * t4.orbit.dist, { from: t4.orbit.dist, to: t5.orbit.dist });
    await hold(['KeyD'], 400);
    const t6 = await track();
    check('D orbits', wrap(t6.orbit.yaw - t5.orbit.yaw) > 0.4 && t6.off < 0.6, { dYaw: wrap(t6.orbit.yaw - t5.orbit.yaw) });
    // N: the next unit, B: back (bots in order: Blue first, by id; a followed unit that has just died: the first)
    const botIds = async () => JSON.parse(await ev('JSON.stringify(acweb.camApi.units().filter(function (u) { return u[11]; }).sort(function (x, y) { return x[2] - y[2] || x[0] - y[0]; }).map(function (u) { return u[0]; }))'));
    await ev('Module._acweb_freeze(1), 1'); await frames(3);          // nobody dies between the list and the keys
    const order = await botIds();
    const idA = (await cam()).follow ? (await cam()).follow.id : null;
    const wantN = order[(order.indexOf(idA) + 1) % order.length];
    await tap('KeyN'); await sleep(1100);
    const fN = (await cam()).follow;
    const tN = fN ? await (async () => { const e = await engineCam(), un = await unitNow(fN.id); return len(sub(e.slice(3), [un[0], un[1] + 0.6, un[2]])); })() : 99;
    check('N follows the next unit', order.length >= 2 && !!fN && fN.id === wantN && fN.id !== idA && tN < 1.0, { from: idA, to: fN, off: tN, order });
    await shot('follow-next');
    await tap('KeyB'); await sleep(300);
    const wantB = order[(order.indexOf(wantN) - 1 + order.length) % order.length];
    check('B goes back to the previous one', ((await cam()).follow || {}).id === wantB, { follow: (await cam()).follow, want: wantB });
    await ev('Module._acweb_freeze(0), 1');
    await sleep(900);
    // A unit on the move (a grabber: it hauls ore all game and nobody shoots it this early): the camera goes with
    // it, and C rides behind it (the orbit's yaw goes to the unit's heading and stays there); C again: a free orbit.
    {
      const g = JSON.parse(await ev('JSON.stringify(acweb.camApi.units().filter(function (u) { return /Grabber/.test(u[10]); })[0] || null)'));
      check('a grabber to follow', !!g, { unit: g && g.slice(0, 3) });
      if (g) {
        await ev('acweb.camApi.follow(' + JSON.stringify(g) + '), 1'); await sleep(1000);
        let moved = 0, uA = null, uB = null;
        for (let tries = 0; tries < 6 && moved < 2; tries++) {            // until it has driven 2 m (it may be loading ore)
          uA = await unitNow(g[0]);
          await ev('Module._acweb_speed(2), 1'); await sleep(1500); await ev('Module._acweb_speed(' + Number(args.slow || 0.25) + '), 1'); await sleep(500);
          uB = await unitNow(g[0]);
          moved = uA && uB ? Math.hypot(uB[0] - uA[0], uB[2] - uA[2]) : 0;
        }
        const t7 = await track2(g[0]);
        check('the camera stays on a unit that moves', moved >= 2 && t7.off < 1.0 && t7.dist < 1.3 * t7.orbit.dist, { unitMoved: moved, off: t7.off, dist: t7.dist });
        await tap('KeyC');
        await ev('Module._acweb_speed(2), 1'); await sleep(1500); await ev('Module._acweb_speed(' + Number(args.slow || 0.25) + '), 1'); await sleep(900);
        const un = await unitNow(g[0]), o = await orbit();
        const mv = [uB[0] - uA[0], uB[2] - uA[2]];
        check('C rides behind the unit: the view turns to its heading', !!un && o.ride && Math.abs(wrap(o.yaw - un[4])) < 0.25 && /Riding behind/.test(await chipText()),
              { orbitYaw: o.yaw, heading: un && un[4], chip: (await chipText()).slice(0, 50) });
        // the heading against the way it drives, over a short straight stretch (it turns a lot around its base)
        let straight = null;
        await ev('Module._acweb_speed(2), 1');
        for (let i = 0; i < 40 && !straight; i++) {
            const p = await unitNow(g[0]); await sleep(250); const q = await unitNow(g[0]);
            if (p && q && Math.hypot(q[0] - p[0], q[2] - p[2]) > 0.7 && Math.abs(wrap(q[4] - p[4])) < 0.08) straight = { movement: Math.atan2(q[0] - p[0], q[2] - p[2]), heading: q[4], moved: Math.hypot(q[0] - p[0], q[2] - p[2]) };
        }
        await ev('Module._acweb_speed(' + Number(args.slow || 0.25) + '), 1');
        // (a grabber also reverses: the heading is then opposite to the movement)
        const offH = straight ? Math.abs(wrap(straight.movement - straight.heading)) : null;
        check('the heading the engine reports is the line the unit drives along', straight && (offH < 0.2 || offH > Math.PI - 0.2), Object.assign({ offRad: offH, chordOverTheTurn: Math.atan2(mv[0], mv[1]) }, straight || {}));
        await shot('follow-ride');
        await tap('KeyC'); await sleep(200);
        check('C again: a free orbit', (await orbit()).ride === false && /Following/.test(await chipText()), {});
      }
    }
    // Esc lets go: the free camera continues from the same view
    const eA = await engineCam();
    await ev('Module._acweb_freeze(1), 1'); await frames(3);
    const eF = await engineCam();
    await tap('Escape'); await frames(3);
    const eG = await engineCam();
    await ev('Module._acweb_freeze(0), 1');
    c = await cam();
    const dA = unit(sub(eF.slice(3), eF.slice(0, 3))), dB = unit(sub(eG.slice(3), eG.slice(0, 3)));
    check('Esc lets go of the unit: free camera, same view', c.mode === 'free' && !c.follow && len(sub(eF.slice(0, 3), eG.slice(0, 3))) < 0.05 && Math.acos(Math.min(1, dot(dA, dB))) < 0.002,
          { mode: c.mode, eyeMoved: len(sub(eF.slice(0, 3), eG.slice(0, 3))), turnedRad: Math.acos(Math.min(1, dot(dA, dB))), chip: await chipText(), before: eA });
    [a, b] = await hold(['KeyS'], 400);
    check('and it flies again (S back)', -dot(sub(b.pos, a.pos), dirOf(a)) > 3, { moved: len(sub(b.pos, a.pos)) });
    // N from the free camera: the unit nearest the middle of the view
    await tap('KeyN'); await sleep(200);
    c = await cam();
    check('N from the free camera follows a unit in view', c.mode === 'follow' && !!c.follow, { follow: c.follow });
    // a unit that is gone: the camera lets go by itself
    await ev('acweb.camApi.follow([999999, 0, 1, 0, 0, 0, 0.5, 0.5, 10, 1, "WingedShooter", 1]), 1'); await sleep(300);
    c = await cam();
    check('a followed unit that is gone: back to the free camera', c.mode === 'free' && !c.follow, { mode: c.mode });
    // from the automatic camera: a click on a unit takes the camera and follows
    await tap('Tab'); await sleep(1500);
    // (round 7) frozen and still for this click too: the director's view moves on between the picker's answer and
    // the click (Firefox: the click followed the other team's grabber)
    await stillView();
    const vis = (u) => u[8] > 0 && u[6] > 0.08 && u[6] < 0.92 && u[7] > 0.12 && u[7] < 0.88;
    let l2 = JSON.parse(await ev('JSON.stringify(acweb.camApi.units())')).filter(vis);
    if (l2.some((u) => u[11])) l2 = l2.filter((u) => u[11]);            // a bot if the director shows one, else a building
    if (l2.length) {
      const [vx, vy] = px(l2[0]);
      const want = JSON.parse(await ev('JSON.stringify(acweb.camApi.pickAt(' + vx + ',' + vy + '))'));
      await drv.mouse('move', vx, vy); await drv.mouse('down', vx, vy); await sleep(40); await drv.mouse('up', vx, vy);
      await sleep(300);
      c = await cam();
      check('automatic camera: a click on a unit follows it', c.mode === 'follow' && c.follow && want && c.follow.id === want[0], { follow: c.follow, picked: want && want.slice(0, 3) });
      await ev('Module._acweb_freeze(0), 1');
      await drv.mouse('move', rect.x + 30, rect.y + rect.height - 30); await drv.mouse('down', rect.x + 30, rect.y + rect.height - 30); await sleep(40); await drv.mouse('up', rect.x + 30, rect.y + rect.height - 30);
      await sleep(900);
      await tap('Tab'); await sleep(300);
      check('Tab from following gives the camera back', (await cam()).mode === 'auto' && !(await cam()).follow, { button: await ev('document.getElementById("cam").textContent') });
    } else { await ev('Module._acweb_freeze(0), 1'); check('automatic camera: a click on a unit follows it', false, { reason: 'no unit in the director\'s view' }); }
    if ((await cam()).mode !== 'auto') await tap('Tab');
    await tap('Tab'); await sleep(300);                                   // free again for what follows
    if (await ev('document.pointerLockElement != null')) { await ev('document.exitPointerLock(), 1'); await sleep(200); }
  }
}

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
{ // a click on empty ground or sky (on a unit it would follow the unit, and the limits below need the free camera)
  let px = cx, py = cy;
  for (const [fx, fy] of [[0.5, 0.5], [0.5, 0.2], [0.3, 0.2], [0.7, 0.2], [0.5, 0.8], [0.2, 0.5], [0.8, 0.5]]) {
    px = rect.x + fx * rect.width; py = rect.y + fy * rect.height;
    if (!JSON.parse(await ev('JSON.stringify(acweb.camApi.pickAt(' + px + ',' + py + ') || null)'))) break;
  }
  await drv.mouse('move', px, py); await drv.mouse('down', px, py); await sleep(40); await drv.mouse('up', px, py);
}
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

// 7b. the game's speed: - slower, + faster (the page starts at 2; the test itself drives the engine at 0.25)
{
  const rate = async () => { const g0 = await gameTime(), t0 = Date.now(); await sleep(1000); return (await gameTime() - g0) / ((Date.now() - t0) / 1000); };
  await tap('Minus'); await sleep(150);
  const s1 = await ev('acweb.speedNow'), r1 = await rate();
  await tap('Minus'); await tap('Minus'); await tap('Minus'); await sleep(150);
  const s2 = await ev('acweb.speedNow'), r2 = await rate();
  await tap('Equal'); await tap('Equal'); await tap('Equal'); await tap('Equal'); await tap('Equal'); await sleep(150);
  const s3 = await ev('acweb.speedNow');
  await tap('Minus'); await sleep(100);
  const s4 = await ev('acweb.speedNow');
  check('- and + change the game speed (2 -> 1 -> 0.25 at the least -> 4 at the most -> 2), the clock follows', s1 === 1 && s2 === 0.25 && s3 === 4 && s4 === 2 && Math.abs(r1 - 1) < 0.25 && Math.abs(r2 - 0.25) < 0.08,
        { speeds: [s1, s2, s3, s4], gameSecondsPerSecond: [r1, r2] });
  await ev('acweb.speedNow = null, Module._acweb_speed(' + Number(args.slow || 0.25) + '), 1');
}

// 8. gamepad (standard mapping): sticks, triggers, dead zone, A = toggle, Y = fight, bumpers = speed
await ev('acweb.camApi.setSpeed(22, true), 1');
await tap('KeyF'); await sleep(1800);        // back from the map's corner
await ev('acweb.camApi.state.focuses = 1, 1');
// a device that reports nonsense at rest and no button (some keyboards and mice appear as gamepads) never drives
await pad2([0.7, -1, 0.4, 0.9, -1, 1], new Array(12).fill(0), '', 'odd device');
a = await cam(); await sleep(700); b = await cam();
check('a device with odd resting axes and no button press does not move the camera', len(sub(b.pos, a.pos)) < 0.01 && Math.abs(wrap(b.yaw - a.yaw)) < 1e-6 && b.pad === null, { moved: len(sub(b.pos, a.pos)), pad: b.pad });
await pad([0, 0, 0, 0]); await sleep(300);
check('an idle pad is not announced until it is used', (await cam()).pad === null, { pad: (await cam()).pad });
const padHold = async (axes, buttons, ms) => { const p = await cam(); await pad(axes, buttons); await sleep(ms); await pad([0, 0, 0, 0]); await sleep(700); return [p, await cam()]; };
[a, b] = await padHold([0, -1, 0, 0], null, 600);
d = sub(b.pos, a.pos);
check('left stick up flies forward', dot(d, dirOf(a)) > 5 && dot(d, dirOf(a)) / len(d) > 0.97, { moved: len(d) });
check('gamepad seen once used (standard layout)', b.pad === 'camtest pad' && b.padLayout && b.padLayout.std === true, { pad: b.pad, layout: b.padLayout });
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
// X follows the unit in view, RB / LB the next / previous one, B lets go
[a, b] = await padHold([0, 0, 0, 0], btn(2), 150);
const padF = b.follow;
check('X follows a unit', b.mode === 'follow' && !!padF, { follow: padF });
[a, b] = await padHold([0, 0, 0, 0], btn(5), 150);
check('RB while following = the next unit (not the speed)', b.follow && padF && b.follow.id !== padF.id && b.speed === a.speed, { follow: b.follow });
[a, b] = await padHold([0, 0, 0, 0], btn(4), 150);
check('LB = the previous unit', b.follow && padF && b.follow.id === padF.id, { follow: b.follow });
let o1 = await orbit();
await pad([0, 0, 1, 0]); await sleep(400); await pad([0, 0, 0, 0]); await sleep(200);
let o2 = await orbit();
check('right stick orbits the followed unit', wrap(o2.yaw - o1.yaw) > 0.6, { dYaw: wrap(o2.yaw - o1.yaw) });
await pad([0, 0, 0, 0], btn(7)); await sleep(400); await pad([0, 0, 0, 0]); await sleep(200);
let o3 = await orbit();
check('right trigger zooms in', o3.dist < 0.75 * o2.dist, { from: o2.dist, to: o3.dist });
await pad([0, 1, 0, 0]); await sleep(400); await pad([0, 0, 0, 0]); await sleep(200);
check('left stick down zooms out', (await orbit()).dist > 1.3 * o3.dist, { to: (await orbit()).dist });
await shot('follow-pad');
await pad([0, 0, 0, 0], btn(13)); await sleep(150); await pad([0, 0, 0, 0]); await sleep(150);
check('d-pad down = the duel slower', await ev('acweb.speedNow') === 1, { speedNow: await ev('acweb.speedNow') });
await ev('acweb.speedNow = null, Module._acweb_speed(' + Number(args.slow || 0.25) + '), 1');
[a, b] = await padHold([0, 0, 0, 0], btn(1), 150);
check('B lets go (free camera)', b.mode === 'free' && !b.follow, { mode: b.mode });
await ev('acweb.camApi.setSpeed(22, true), 1');
await pad(null); await pad2(null); await sleep(200);

// Pads without the standard mapping: conservative. The left stick and the buttons work at once; the other axes
// only once they have shown what they are (a stick rests at 0, a trigger at -1, and reads 0 until first touched).
const NS = 'raw pad (xpad layout)';
const ns = async (axes, ms, buttons) => { await pad(axes, buttons || new Array(11).fill(0), '', NS); await sleep(ms); };
await ns([0, 0, 0, 0, 0, 0, 0, 0], 200);
[a] = [await cam()]; await ns([0, -0.9, 0, 0, 0, 0, 0, 0], 500); await ns([0, 0, 0, 0, 0, 0, 0, 0], 600); b = await cam();
d = sub(b.pos, a.pos);
check('non-standard pad: the left stick flies at once', dot(d, dirOf(a)) > 4 && b.pad === NS && b.padLayout && b.padLayout.std === false, { moved: len(d), layout: b.padLayout, mapping: b.padMapping });
a = await cam(); await ns([0, 0, 0, 0.9, 0, 0, 0, 0], 300); await ns([0, 0, 0, 0, 0, 0, 0, 0], 100); b = await cam();
check('non-standard pad: an axis not yet understood does nothing', Math.abs(wrap(b.yaw - a.yaw)) < 1e-6 && Math.abs(b.pos[1] - a.pos[1]) < 0.05, { dYaw: wrap(b.yaw - a.yaw), layout: b.padLayout });
// the right stick is wiggled, comes to rest: axes 3 / 4 are a stick
for (const v of [[0.3, 0.2], [0.6, -0.4], [-0.5, 0.3], [0.2, -0.2]]) await ns([0, 0, 0, v[0], v[1], 0, 0, 0], 90);
await ns([0, 0, 0, 0, 0, 0, 0, 0], 800);
a = await cam(); await ns([0, 0, 0, 0.95, 0, 0, 0, 0], 500); await ns([0, 0, 0, 0, 0, 0, 0, 0], 500); b = await cam();
check('non-standard pad: once moved and rested, axes 3 / 4 are the right stick; untouched trigger axes (0) do not move it',
      wrap(b.yaw - a.yaw) > 0.7 && Math.abs(b.pos[1] - a.pos[1]) < 0.05 && b.padLayout && String(b.padLayout.look) === '3,4', { dYaw: wrap(b.yaw - a.yaw), dy: b.pos[1] - a.pos[1], layout: b.padLayout });
a = await cam(); await ns([0, 0, -1, 0, 0, 0.5, 0, 0], 120); await ns([0, 0, -1, 0, 0, 1, 0, 0], 400); await ns([0, 0, -1, 0, 0, -1, 0, 0], 600); b = await cam();
check('non-standard pad: trigger axis 5 goes up; axis 2 resting at -1 is not a push', b.pos[1] - a.pos[1] > 4, { up: b.pos[1] - a.pos[1], layout: b.padLayout });
[a] = [await cam()]; await ns([0, 0, -1, 0, 0, -1, 0, 0], 80, btn(0).slice(0, 11)); await ns([0, 0, -1, 0, 0, -1, 0, 0], 300); b = await cam();
check('non-standard pad: button 0 gives the camera back', a.mode === 'free' && b.mode === 'auto', { mode: b.mode });
await ns([0, 0, -1, 0, 0, -1, 0, 0], 80, btn(0).slice(0, 11)); await ns([0, 0, -1, 0, 0, -1, 0, 0], 300);
// another raw layout (Windows DirectInput): triggers on axes 3 / 4 resting at -1 from the start, right stick 2 / 5
const DI = 'raw pad (DirectInput layout)';
const di = async (axes, ms, buttons) => { await pad(axes, buttons || new Array(12).fill(0), '', DI); await sleep(ms); };
await di([0, 0, 0, -1, -1, 0], 60, btn(1).slice(0, 12)); await di([0, 0, 0, -1, -1, 0], 200);
a = await cam(); await di([0, 0, 0.9, -1, -1, 0], 300); await di([0, 0, 0, -1, -1, 0], 1200); b = await cam();
check('DirectInput-like pad: nothing is guessed in the first second', Math.abs(wrap(b.yaw - a.yaw)) < 1e-6 && Math.abs(b.pos[1] - a.pos[1]) < 0.05, { dYaw: wrap(b.yaw - a.yaw), dy: b.pos[1] - a.pos[1] });
a = await cam(); await di([0, 0, 0.9, -1, -1, 0], 400); await di([0, 0, 0, -1, -1, 0], 400); b = await cam();
const diYaw = wrap(b.yaw - a.yaw);
a = await cam(); await di([0, 0, 0, -1, 1, 0], 400); await di([0, 0, 0, -1, -1, 0], 500); b = await cam();
check('DirectInput-like pad: triggers resting at -1 on axes 3 / 4 -> right stick 2 / 5, axis 4 goes up', diYaw > 0.5 && b.pos[1] - a.pos[1] > 4 && String(b.padLayout.look) === '2,5',
      { dYaw: diYaw, up: b.pos[1] - a.pos[1], layout: b.padLayout });
await pad(null); await sleep(300);
check('the pad unplugged: forgotten', (await cam()).pad === null && (await cam()).mode === 'free', { pad: (await cam()).pad, mode: (await cam()).mode });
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
  // a tap on a unit follows it (N, then Esc: a free camera with a bot in the middle of the view)
  await tap('KeyN'); await sleep(1200); await tap('Escape'); await sleep(300);
  const tl = JSON.parse(await ev('JSON.stringify(acweb.camApi.units())')).filter((u) => u[11] && u[8] > 0 && u[6] > 0.08 && u[6] < 0.92 && u[7] > 0.12 && u[7] < 0.88);
  if (tl.length) {
    const tx = rect.x + tl[0][6] * rect.width, ty = rect.y + tl[0][7] * rect.height;
    const want = JSON.parse(await ev('JSON.stringify(acweb.camApi.pickAt(' + tx + ',' + ty + '))'));
    await drv.touch('start', [[tx, ty]]); await sleep(50); await drv.touch('end', []);
    await sleep(500);
    c = await cam();
    check('touch: a tap on a unit follows it', c.mode === 'follow' && c.follow && want && c.follow.id === want[0], { follow: c.follow });
    for (let i = 0; i < 2; i++) { await drv.touch('start', [[rect.x + 40, rect.y + 40]]); await sleep(40); await drv.touch('end', []); await sleep(90); }
    await sleep(200);
    check('touch: a double-tap gives the camera back from following', (await cam()).mode === 'auto', {});
    await tap('Tab'); await sleep(200);
  } else check('touch: a tap on a unit follows it', false, { reason: 'no bot in view' });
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
let end = null, stateFile = null, followsAtEnd = 0;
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
    const code = ['KeyW', 'KeyD', 'KeyE', 'KeyA', 'KeyS', 'KeyQ', 'KeyF', 'KeyP', 'Enter', 'Space', 'KeyN', 'KeyD', 'KeyW', 'KeyN', 'KeyB', 'Escape'][k++ % 16];
    if (code === 'KeyN') followsAtEnd++;
    await drv.key('down', code); await sleep(250); await drv.key('up', code);
    await drv.mouse('move', cx + 100 * Math.sin(k), cy + 60 * Math.cos(k));
    if (k % 7 === 0) { await drv.mouse('down', cx, cy); await drv.mouse('move', cx + 30, cy + 10); await drv.mouse('up', cx + 30, cy + 10); }
  }
  await pad(null);
  await sleep(800);
  end = JSON.parse(await ev('JSON.stringify({ result: acweb.result, gameSeconds: acweb.gameSeconds, duel: acweb.duel, state: acweb.state, stayed: !!acweb.stayed, mode: (acweb.cam || {}).mode, frames: (acweb.cam || {}).frames, follows: (acweb.cam || {}).follows })'));
  end.referee = (/CBRESULT.*/.exec(fs.readFileSync(path.join(out, 'console.log'), 'utf8')) || [''])[0];
  // (round 7) The page's clock at the result is read at the frame that shows it, so it differs by a frame's steps
  // from run to run (254.43 and 254.463 seen for one game; the old window of 0.06 s round 254.4 failed at times).
  // The referee's own time is the same in every run of a game: --expect-referee <t> asks for exactly that line
  // (t=<t> in CBRESULT), and the page's clock then only has to be within 0.5 s.
  const wantW = Number(args['expect-winner'] || 1), wantT = Number(args['expect-seconds'] || 280.4);
  const wantRef = args['expect-referee'], refT = (/CBRESULT .*? t=([\d.]+)/.exec(end.referee) || [])[1];
  end.refereeT = refT;
  check('the duel ends as without the camera (seed ' + seed + ': team ' + wantW + ' by KO at ~' + wantT + ' game-s' + (wantRef ? ', referee t=' + wantRef : '') + ')',
        end.duel && end.duel.winner === wantW && (wantRef ? refT === String(wantRef) && Math.abs(end.gameSeconds - wantT) < 0.5 : Math.abs(end.gameSeconds - wantT) < 0.06)
        && (plain || (end.frames > 500 && end.follows > 5)), end);
  const over = JSON.parse(await ev('(function () { var r = document.getElementById("result"), b = document.getElementById("replay"); var q = b && b.getBoundingClientRect();' +
    'return JSON.stringify({ shown: r.classList.contains("shown"), text: r.textContent.slice(0, 60), replayOnTop: !!b && document.elementFromPoint(q.x + q.width / 2, q.y + q.height / 2) === b }); })()'));
  check('the result overlay shows and its buttons are clickable', over.shown && over.replayOnTop, over);
  await shot('result');

  // 13. the battlefield stays after the result: the engine draws on with the objects stopped, the camera flies over
  // it and follows units, the overlay moves out of the way and "Replay this one" still works.
  const stayed = await ev('!!(Module._acweb_stayed && Module._acweb_stayed())');
  if (plain || !info.cam) console.log('  info  after the result: state ' + end.state + ', stayed ' + stayed);
  else if (args.query && /stay=0/.test(args.query)) check('stay=0: the engine quits at the result, as before', end.state === 'exited' && !stayed, { state: end.state });
  else {
    let c;
    check('the engine keeps running after the result', stayed && end.state === 'running' && end.stayed, { state: end.state, stayed });
    const objsAt = async () => JSON.parse(await ev('Module._acweb_objects(), JSON.stringify(Module.acwebObjects)'));
    if ((await cam()).mode !== 'auto') await tap('Tab');
    const o1 = await objsAt(), g1 = await gameTime(), f1 = await ev('new Promise(function (r) { var n = 0, t0 = performance.now(); (function f(t) { n++; if (t - t0 >= 2000) r(n); else requestAnimationFrame(f); })(t0); })');
    const o2 = await objsAt(), g2 = await gameTime();
    const same = o1.length === o2.length && o1.every((o, i) => o.id === o2[i].id && o.x === o2[i].x && o.y === o2[i].y && o.z === o2[i].z && o.shield === o2[i].shield);
    check('after the result the objects stand still (2 s apart: same positions and shields)', same && o1.length > 5, { objects: o1.length, after: o2.length, framesIn2s: f1, clockMoved: g2 - g1 });
    await ev('document.getElementById("fly").click(), 1'); await sleep(300);
    c = await cam();
    check('"Fly over the battlefield" takes the camera; the result shrinks to a strip at the top', c.mode === 'free' && await ev('document.getElementById("result").classList.contains("mini")'), { mode: c.mode });
    await ev('acweb.camApi.setSpeed(40, true), 1');
    const s1 = await shot('after-result-fly-1');
    let [fa, fb] = await hold(['KeyW'], 900);
    await drv.mouse('move', cx, cy); await drv.mouse('down', cx, cy);
    for (let i = 1; i <= 10; i++) { await drv.mouse('move', cx + 30 * i, cy); await sleep(16); }
    await drv.mouse('up', cx + 300, cy); await sleep(300);
    const eng = await engineCam();
    fb = await cam();
    const s2 = await shot('after-result-fly-2');
    const differ = !fs.readFileSync(path.join(out, s1)).equals(fs.readFileSync(path.join(out, s2)));
    check('the free camera flies over the final battlefield (the engine draws the new view)', len(sub(fb.pos, fa.pos)) > 15 && len(sub(eng.slice(0, 3), fb.pos)) < 0.5 && Math.abs(wrap(fb.yaw - fa.yaw)) > 0.5 && differ,
          { moved: len(sub(fb.pos, fa.pos)), turned: wrap(fb.yaw - fa.yaw), pictureChanged: differ, files: [s1, s2] });
    await tap('KeyN'); await sleep(1200);
    c = await cam();
    const un = c.follow ? await unitNow(c.follow.id) : null;
    const e3 = await engineCam();
    check('a unit can be followed after the result', c.mode === 'follow' && !!un && len(sub(e3.slice(3), [un[0], un[1] + 0.6, un[2]])) < 0.6, { follow: c.follow });
    await shot('after-result-follow');
    await tap('Tab'); await sleep(3000);
    const e4 = await engineCam(); await sleep(1500); const e5 = await engineCam();
    const fin = (fs.readFileSync(path.join(out, 'console.log'), 'utf8').match(/DUELCAM.*shot=finale.*/g) || []);
    check('the director circles the winners after the result (its eye moves; DUELCAM shot=finale)', len(sub(e5.slice(0, 3), e4.slice(0, 3))) > 0.5 && fin.length >= 1 && /why=result/.test(fin[0]),
          { movedIn1500ms: len(sub(e5.slice(0, 3), e4.slice(0, 3))), cuts: fin.map((l) => l.replace(/^.*DUELCAM /, '')).slice(0, 4), speed: await ev('Module._acweb_gametime && 1') });
    await shot('after-result-director');
    await sleep(4500);     // 7 s after the result at the latest: the strip
    const strip = JSON.parse(await ev('(function () { var r = document.getElementById("result"), q = r.getBoundingClientRect(), b = document.getElementById("replay").getBoundingClientRect(), s = document.getElementById("stage").getBoundingClientRect();' +
      'return JSON.stringify({ mini: r.classList.contains("mini"), top: q.top - s.top, height: q.height, replayOnTop: document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2) === document.getElementById("replay") }); })()'));
    check('the result is a small card at the top with its buttons still clickable', strip.mini && strip.top < 20 && strip.height < 130 && strip.replayOnTop, strip);
    const lines = fs.readFileSync(path.join(out, 'console.log'), 'utf8');
    check('one result only (YOU WIN / YOU LOSE and CBRESULT logged once), no exit', (lines.match(/YOU (WIN|LOSE)/g) || []).length === 1 && (lines.match(/msg: CBRESULT/g) || []).length === 1 && !/Exiting with code/.test(lines) && await ev('acweb.state') === 'running',
          { results: (lines.match(/YOU (WIN|LOSE)/g) || []).length, referee: (lines.match(/msg: CBRESULT/g) || []).length });

    // 14. "Replay this one" reloads the same seed; the camera's settings come back (or, without storage, the defaults)
    if (!args['no-reload']) {
      await ev('acweb.camApi.enter(), acweb.camApi.setSpeed(37, true), 1'); await sleep(600);
      const stored = await ev('(function () { try { return localStorage.getItem("acweb.cam"); } catch (e) { return "blocked: " + e.name; } })()');
      await ev('window.__old = 1, document.getElementById("replay").click(), 1');
      await sleep(500);
      await waitFor('!window.__old && !!(window.acweb && acweb.levelLoaded && window.Module && Module._acweb_gametime && acweb.camApi)', 'the replay to load', 240);
      const again = JSON.parse(await ev('JSON.stringify({ seed: acweb.seed, result: acweb.result, search: location.search, speed: acweb.cam.speed, helpSeen: acweb.cam.helpSeen, stored: acweb.cam.stored })'));
      check('"Replay this one" starts the same seed again', again.seed === seed && again.result === null, again);
      await seekTo(20);
      await tap('Tab'); await sleep(400);
      c = await cam();
      const panel = await ev('document.getElementById("camHelp").classList.contains("shown")');
      if (args['no-storage']) check('without storage: the camera works, from its defaults (speed 22, the controls panel shows)', c.mode === 'free' && c.speed === 22 && panel && c.stored === false, { stored, speed: c.speed, panel, flag: c.stored });
      else check('the fly speed and "controls seen" are remembered (speed 37, no panel at the take-over, ? still shows it)', c.mode === 'free' && c.speed === 37 && !panel && c.helpSeen === true, { stored, speed: c.speed, panel });
      await tap('Slash'); await sleep(200);
      check('? shows the controls after the reload', await ev('document.getElementById("camHelp").classList.contains("shown")'), {});
      await shot('replay');
    }
  }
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
