#!/usr/bin/env node
// Plays the full game's page on a real Android phone (Chrome remote debugging through adb): a scenario script taps,
// drags and takes pictures through the tab's own debugging socket, and types with `adb shell input` (what a keyboard
// plugged into the phone would send), which is only done while our tab is the one in front.
//
//   node phoneplay.mjs --serial <adb serial> --url 'http://<lan host>:8766/r5phone/?scene=exercises101' --out <dir>
//                      --script <scenario.mjs> [--adb ~/.local/bin/adb] [--port 9222] [--keep]
//
// The scenario's default export is `async function (h)`; h has:
//   ev(js)                     evaluates in our tab
//   tap(fx, fy), drag(fx0, fy0, fx1, fy1, ms), pinch(fx, fy, d0, d1, ms)   fingers, in fractions of the canvas
//   tapAt(x, y)                a finger's tap at CSS pixels of the page (the page's own buttons)
//   touch(type, points)        a raw touch event (points in CSS pixels)
//   text(s)                    `adb shell input text` (refused unless our tab is visible and has the focus)
//   keyevent(name)             `adb shell input keyevent` (same rule), e.g. KEYCODE_ENTER, KEYCODE_BACK
//   shot(name)                 the tab's own picture (the page only: no keyboard, no system bars)
//   screen(name)               the phone's whole screen (adb screencap; refused unless our tab is in front)
//   health(), sleep(ms), log()
//
// Privacy: as phonelab.mjs. One tab of our own, found by a token; nobody else's tab is read, listed or closed; input
// and screen pictures only while our tab is in front; the tab is closed at the end (--keep leaves it).
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const k = process.argv[i].replace(/^--/, '');
  if (k === 'keep') args[k] = true; else args[k] = process.argv[++i];
}
if (!args.serial || !args.url || !args.out || !args.script) { console.error('phoneplay: --serial, --url, --out and --script are required'); process.exit(2); }
const adbBin = args.adb || path.join(os.homedir(), '.local/bin/adb');
const port = Number(args.port || 9222);
fs.mkdirSync(args.out, { recursive: true });
const adb = (...a) => execFileSync(adbBin, ['-s', args.serial, ...a], { encoding: 'utf8', timeout: 60000 });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

function health() {
  let thermal = '', battery = '';
  try { thermal = adb('shell', 'dumpsys', 'thermalservice'); } catch (e) { thermal = ''; }
  try { battery = adb('shell', 'dumpsys', 'battery'); } catch (e) { battery = ''; }
  const status = /Thermal Status:\s*(\d+)/.exec(thermal);
  const temp = (name) => { let v = null; const re = new RegExp('mValue=([\\d.]+)[^}]*mName=' + name + '[,}]', 'g'); let m; while ((m = re.exec(thermal))) v = Number(m[1]); return v; };
  const level = /level:\s*(\d+)/.exec(battery);
  return { thermalStatus: status ? Number(status[1]) : null, cpu: temp('CPU\\w*'), battery: level ? Number(level[1]) : null };
}

if (adb('get-state').trim() !== 'device') { console.error('phoneplay: the phone is not connected or not authorized: stop and tell the human'); process.exit(3); }
const before = health();
console.log('phoneplay: before: ' + JSON.stringify(before));
if (before.battery != null && before.battery < 10) { console.error('phoneplay: battery under 10 %'); process.exit(4); }
adb('forward', 'tcp:' + port, 'localabstract:chrome_devtools_remote');
const origin = /^https?:\/\/[^/]+\/[^/?]*/.exec(args.url)[0];
const blank = origin + '/phonelab-blank?lab=' + Date.now().toString(36) + Math.random().toString(36).slice(2, 8);
adb('shell', 'am', 'start', '-a', 'android.intent.action.VIEW', '-d', blank, '-n', 'com.android.chrome/com.google.android.apps.chrome.Main');
const version = await (async function () {
  for (let tries = 0; ; tries++) {
    try { return await (await fetch('http://127.0.0.1:' + port + '/json/version')).json(); }
    catch (e) { if (tries >= 40) throw e; await sleep(500); }
  }
})();
const made = await (async function () {
  for (let tries = 0; tries < 20; tries++) {
    await sleep(500);
    const b = new WebSocket(version.webSocketDebuggerUrl.replace(/^ws:\/\/[^/]+/, 'ws://127.0.0.1:' + port));
    await new Promise((ok, bad) => { b.onopen = ok; b.onerror = () => bad(new Error('browser socket')); });
    const id = await new Promise((ok) => {
      b.onmessage = (ev) => {
        const m = JSON.parse(ev.data);
        if (m.id !== 1) return;
        const mine = ((m.result || {}).targetInfos || []).filter((t) => t.url === blank)[0];   // (the other tabs' entries are dropped here, unread)
        ok(mine ? mine.targetId : null);
      };
      b.send(JSON.stringify({ id: 1, method: 'Target.getTargets' }));
    });
    b.close();
    if (id) return id;
  }
  return null;
})();
if (!made) { console.error('phoneplay: our tab did not appear'); process.exit(5); }
const ws = new WebSocket('ws://127.0.0.1:' + port + '/devtools/page/' + made);
await new Promise((ok, bad) => { ws.onopen = ok; ws.onerror = () => bad(new Error('socket')); });
let nextId = 1;
const waiting = new Map(), consoleLines = [];
ws.onmessage = (ev) => {
  const m = JSON.parse(ev.data);
  if (m.id && waiting.has(m.id)) { const w = waiting.get(m.id); waiting.delete(m.id); if (m.error) w.bad(new Error(m.error.message)); else w.ok(m.result); }
  else if (m.method === 'Runtime.consoleAPICalled') consoleLines.push(m.params.args.map((a) => a.value !== undefined ? String(a.value) : (a.description || '')).join(' '));
  else if (m.method === 'Runtime.exceptionThrown') consoleLines.push('EXCEPTION ' + (m.params.exceptionDetails.exception && m.params.exceptionDetails.exception.description || m.params.exceptionDetails.text));
};
const cdp = (method, params) => new Promise((ok, bad) => { const id = nextId++; waiting.set(id, { ok, bad }); ws.send(JSON.stringify({ id, method, params: params || {} })); });
const ev = async (expr) => {
  const r = await cdp('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true });
  if (r.exceptionDetails) throw new Error('page: ' + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
  return r.result.value;
};
// our tab is the one the phone shows, and it has the focus: the rule for `adb shell input` and for screen pictures
const inFront = async () => (await ev('document.visibilityState === "visible" && document.hasFocus()').catch(() => false)) === true;
const box = () => ev('(function () { const r = document.getElementById("canvas").getBoundingClientRect(); return { x: r.left, y: r.top, width: r.width, height: r.height }; })()');
const at = async (fx, fy) => { const b = await box(); return { x: b.x + fx * b.width, y: b.y + fy * b.height }; };
const touch = (type, points) => cdp('Input.dispatchTouchEvent', { type, touchPoints: points.map((p) => ({ x: Math.round(p.x), y: Math.round(p.y), id: p.id || 0, radiusX: 8, radiusY: 8, force: 1 })) });
const h = {
  ev, sleep, touch, health, box,
  log: (...a) => console.log('phoneplay:', ...a),
  async shot(name) { const r = await cdp('Page.captureScreenshot', { format: 'png' }); fs.writeFileSync(path.join(args.out, name + '.png'), Buffer.from(r.data, 'base64')); },
  async screen(name) {
    if (!(await inFront())) { console.log('phoneplay: no screen picture (our tab is not in front)'); return false; }
    fs.writeFileSync(path.join(args.out, name + '.png'), execFileSync(adbBin, ['-s', args.serial, 'exec-out', 'screencap', '-p'], { maxBuffer: 64 << 20, timeout: 60000 }));
    return true;
  },
  async text(s) {
    if (!(await inFront())) throw new Error('our tab is not in front: no adb input');
    adb('shell', 'input', 'text', "'" + s.replace(/'/g, "'\\''").replace(/ /g, '%s') + "'");
  },
  async keyevent(name) {
    if (!(await inFront())) throw new Error('our tab is not in front: no adb input');
    adb('shell', 'input', 'keyevent', name);
  },
  async tapAt(x, y) { await touch('touchStart', [{ x, y }]); await sleep(70); await touch('touchEnd', []); },
  async tap(fx, fy) { const p = await at(fx, fy); await h.tapAt(p.x, p.y); },
  async drag(fx0, fy0, fx1, fy1, ms = 400) {
    const a = await at(fx0, fy0), b = await at(fx1, fy1), n = Math.max(4, Math.round(ms / 30));
    await touch('touchStart', [a]);
    for (let i = 1; i <= n; i++) { await touch('touchMove', [{ x: a.x + (b.x - a.x) * i / n, y: a.y + (b.y - a.y) * i / n }]); await sleep(ms / n); }
    await touch('touchEnd', []);
  },
  async pinch(fx, fy, d0, d1, ms = 400) {
    const c = await at(fx, fy), n = Math.max(4, Math.round(ms / 30));
    const two = (d) => [{ x: c.x - d / 2, y: c.y, id: 0 }, { x: c.x + d / 2, y: c.y, id: 1 }];
    await touch('touchStart', two(d0));
    for (let i = 1; i <= n; i++) { await touch('touchMove', two(d0 + (d1 - d0) * i / n)); await sleep(ms / n); }
    await touch('touchEnd', []);
  },
};
let code = 0;
const result = { url: args.url, serial: args.serial, before, date: new Date().toISOString() };
try {
  await cdp('Runtime.enable');
  await cdp('Page.enable');
  await cdp('Page.bringToFront').catch(() => {});
  await cdp('Page.navigate', { url: args.url });
  const t0 = Date.now(), want = /[?&]scene=/.test(args.url) ? 'acweb.levelLoaded' : 'acweb.state === "running"';
  for (;;) {
    if (await ev('!!(window.acweb && ' + want + ' && !document.getElementById("loading").classList.contains("shown"))').catch(() => false)) break;
    if (Date.now() - t0 > 240000) throw new Error('the page did not load in 240 s');
    await sleep(500);
  }
  result.loadS = (Date.now() - t0) / 1000;
  result.page = JSON.parse(await ev('JSON.stringify({ renderer: acweb.renderer, preset: acweb.preset, dpr: devicePixelRatio, size: acweb.size, rung: acweb.rung, inner: [innerWidth, innerHeight], build: (window.ACWEB_BUILD || {}).commit, dirty: (window.ACWEB_BUILD || {}).dirty })'));
  console.log('phoneplay: loaded in ' + result.loadS.toFixed(1) + ' s: ' + JSON.stringify(result.page));
  const scenario = (await import(pathToFileURL(path.resolve(args.script)).href)).default;
  result.result = await scenario(h);
} catch (e) {
  console.error('phoneplay: FAILED: ' + (e && e.stack || e));
  result.error = String(e && e.message || e);
  code = 1;
}
try { await ev('document.fullscreenElement && document.exitFullscreen()'); } catch (e) { /* gone */ }
result.console = consoleLines.filter((l) => /ERROR|EXCEPTION|WARN/.test(l) && !/shadow\d+\.png/.test(l)).slice(0, 100);
result.after = health();
console.log('phoneplay: ' + JSON.stringify(result.result || result.error).slice(0, 1500));
console.log('phoneplay: after: ' + JSON.stringify(result.after));
fs.writeFileSync(path.join(args.out, 'phoneplay.json'), JSON.stringify(result, null, 1));
ws.close();
if (!args.keep) await fetch('http://127.0.0.1:' + port + '/json/close/' + made).catch(() => {});
process.exit(code);
