#!/usr/bin/env node
// Autocolobot web: measure the duel page on a real Android phone over USB (Chrome remote debugging through adb).
//
//   node phonelab.mjs --serial <adb serial> --url 'http://<lan host>:8766/r3int/?bench=1' --out <dir> [--mode bench|stats]
//                     [--seconds 120] [--adb ~/.local/bin/adb] [--port 9222] [--label text] [--keep] [--close-same] [--eval 'js']
//
//   --mode bench   (default when the URL has bench=1) waits for acweb.bench.done, writes bench.json and bench.txt
//   --mode stats   plays for --seconds, records every frame's time: fps mean / 5th percentile, frames over 33 / 50 /
//                  100 ms, the quality ladder's steps (acweb.autoQuality), the ?stats=1 box once a second (stats.json)
//   --eval js      also evaluates this in the page at the end and prints the result
//
// Privacy: the phone is somebody's own. This tool opens ONE tab of its own (an address with a token), finds that tab by
// the token (every other tab's entry is dropped unread, never printed or stored), talks only to that tab's own
// debugging socket, and closes it at the end
// (--keep leaves it open). Heat and battery are read before and after (a throttled phone is not a comparison).
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const k = process.argv[i].replace(/^--/, '');
  if (k === 'keep' || k === 'close-same') args[k] = true; else args[k] = process.argv[++i];
}
if (!args.serial || !args.url || !args.out) { console.error('phonelab: --serial, --url and --out are required'); process.exit(2); }
const adbBin = args.adb || path.join(os.homedir(), '.local/bin/adb');
const port = Number(args.port || 9222);
const mode = args.mode || (/[?&]bench=1/.test(args.url) ? 'bench' : 'stats');
const seconds = Number(args.seconds || 120);
fs.mkdirSync(args.out, { recursive: true });
const adb = function () { return execFileSync(adbBin, ['-s', args.serial].concat(Array.from(arguments)), { encoding: 'utf8', timeout: 30000 }); };
const sleep = function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); };

function health() {
  let thermal = '', battery = '';
  try { thermal = adb('shell', 'dumpsys', 'thermalservice'); } catch (e) { thermal = ''; }
  try { battery = adb('shell', 'dumpsys', 'battery'); } catch (e) { battery = ''; }
  const status = /Thermal Status:\s*(\d+)/.exec(thermal);
  // (the HAL's current readings come after the cached ones: the last value per sensor name wins)
  const temp = function (name) { let v = null; const re = new RegExp('mValue=([\\d.]+)[^}]*mName=' + name + '[,}]', 'g'); let m; while ((m = re.exec(thermal))) v = Number(m[1]); return v; };
  const level = /level:\s*(\d+)/.exec(battery), bt = /temperature:\s*(\d+)/.exec(battery);
  return { thermalStatus: status ? Number(status[1]) : null, cpu: temp('CPU\\w*'), gpu: temp('GPU\\w*'), battery: level ? Number(level[1]) : null,
           batteryTemp: bt ? Number(bt[1]) / 10 : null };
}

const state = adb('get-state').trim();
if (state !== 'device') { console.error('phonelab: adb state is "' + state + '" (not authorized or not connected): stop and tell the human'); process.exit(3); }
const before = health();
console.log('phonelab: before: ' + JSON.stringify(before));
if (before.battery != null && before.battery < 10) { console.error('phonelab: battery under 10 %: not measuring'); process.exit(4); }
adb('forward', 'tcp:' + port, 'localabstract:chrome_devtools_remote');
// Our own tab: Chrome opens a page of our server that carries a token (Android's Chrome refuses PUT /json/new), and the
// tab with exactly that address is the only one this tool keeps, attaches to and later closes.
const origin = /^https?:\/\/[^/]+\/[^/?]*/.exec(args.url)[0];
const blank = origin + '/phonelab-blank?lab=' + Date.now().toString(36) + Math.random().toString(36).slice(2, 8);
adb('shell', 'am', 'start', '-a', 'android.intent.action.VIEW', '-d', blank, '-n', 'com.android.chrome/com.google.android.apps.chrome.Main');
// (Chrome may have been closed: it then takes a few seconds to start and answer)
const version = await (async function () {
  for (let tries = 0; ; tries++) {
    try { return await (await fetch('http://127.0.0.1:' + port + '/json/version')).json(); }
    catch (e) { if (tries >= 40) throw e; await sleep(500); }
  }
})();
// Tabs an earlier run of this tool left behind (it was cut short, or Chrome was): its token pages always, and with
// --close-same the tabs showing exactly this run's address. Nothing else is looked at.
const stale = [];
const made = await (async function () {
  for (let tries = 0; tries < 20; tries++) {
    await sleep(500);
    const b = new WebSocket(version.webSocketDebuggerUrl.replace(/^ws:\/\/[^/]+/, 'ws://127.0.0.1:' + port));
    await new Promise(function (ok, bad) { b.onopen = ok; b.onerror = function () { bad(new Error('browser socket')); }; });
    const id = await new Promise(function (ok) {
      b.onmessage = function (ev) {
        const m = JSON.parse(ev.data);
        if (m.id !== 1) return;
        // (the other tabs' entries are dropped here, unread)
        const infos = (m.result || {}).targetInfos || [];
        const mine = infos.filter(function (t) { return t.url === blank; })[0];
        for (const t of infos) {
          if (t.type !== 'page' || t.url === blank || stale.indexOf(t.targetId) >= 0) continue;
          if (t.url.indexOf(origin + '/phonelab-blank?lab=') === 0 || (args['close-same'] && t.url === args.url)) stale.push(t.targetId);
        }
        ok(mine ? mine.targetId : null);
      };
      b.send(JSON.stringify({ id: 1, method: 'Target.getTargets' }));
    });
    b.close();
    if (id) return { id: id, webSocketDebuggerUrl: 'ws://127.0.0.1:' + port + '/devtools/page/' + id };
  }
  return {};
})();
if (!made.webSocketDebuggerUrl) { console.error('phonelab: our tab did not appear'); process.exit(5); }
for (const id of stale) { if (id !== made.id) await fetch('http://127.0.0.1:' + port + '/json/close/' + id).catch(function () {}); }
if (stale.length) console.log('phonelab: closed ' + stale.length + ' tab(s) left by an earlier run of this tool');
const ws = new WebSocket(made.webSocketDebuggerUrl.replace(/^ws:\/\/[^/]+/, 'ws://127.0.0.1:' + port));
await new Promise(function (ok, bad) { ws.onopen = ok; ws.onerror = function () { bad(new Error('socket')); }; });
let nextId = 1;
const waiting = new Map(), consoleLines = [];
ws.onmessage = function (ev) {
  const m = JSON.parse(ev.data);
  if (m.id && waiting.has(m.id)) { const w = waiting.get(m.id); waiting.delete(m.id); if (m.error) w.bad(new Error(m.error.message)); else w.ok(m.result); }
  else if (m.method === 'Runtime.consoleAPICalled') consoleLines.push(m.params.args.map(function (a) { return a.value !== undefined ? String(a.value) : (a.description || ''); }).join(' '));
  else if (m.method === 'Runtime.exceptionThrown') consoleLines.push('EXCEPTION ' + (m.params.exceptionDetails.exception && m.params.exceptionDetails.exception.description || m.params.exceptionDetails.text));
};
const cdp = function (method, params) {
  return new Promise(function (ok, bad) { const id = nextId++; waiting.set(id, { ok: ok, bad: bad }); ws.send(JSON.stringify({ id: id, method: method, params: params || {} })); });
};
const evaluate = async function (expr) {
  const r = await cdp('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true });
  if (r.exceptionDetails) throw new Error('page: ' + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
  return r.result.value;
};
const shot = async function (name) {
  try { const r = await cdp('Page.captureScreenshot', { format: 'png' }); fs.writeFileSync(path.join(args.out, name), Buffer.from(r.data, 'base64')); } catch (e) { console.log('phonelab: no screenshot (' + e.message + ')'); }
};
let code = 0;
const result = { url: args.url, label: args.label || null, mode: mode, serial: args.serial, before: before, date: new Date().toISOString() };
try {
  await cdp('Runtime.enable');
  await cdp('Page.enable');
  await cdp('Page.bringToFront').catch(function () {});
  // every frame's time, from the first one
  await cdp('Page.addScriptToEvaluateOnNewDocument', { source: `(function () {
    // dts: every frame's time; cbs: the time spent inside that frame's callbacks (the page's own work)
    const L = window.__lab = { dts: [], cbs: [], last: 0, cb: 0 };
    const raf = window.requestAnimationFrame.bind(window);
    window.requestAnimationFrame = function (f) { return raf(function (t) { const a = performance.now(); f(t); L.cb += performance.now() - a; }); };
    // (through the page's own requestAnimationFrame once it has one: a frame the page's pacing skips is not a frame)
    (function tick(now) { window.requestAnimationFrame(tick); if (L.on) { if (L.last) { L.dts.push(now - L.last); L.cbs.push(L.cb); } L.last = now; } L.cb = 0; })(0);
  })();` });
  await cdp('Page.navigate', { url: args.url });
  const t0 = Date.now();
  for (;;) {
    if (await evaluate('!!(window.acweb && window.acweb.levelLoaded)').catch(function () { return false; })) break;
    if (Date.now() - t0 > 180000) throw new Error('the level did not load in 180 s');
    await sleep(500);
  }
  result.loadS = (Date.now() - t0) / 1000;
  result.page = await evaluate('JSON.stringify({ renderer: acweb.renderer, preset: acweb.preset, dpr: window.devicePixelRatio, size: acweb.size, rung: acweb.rung, seed: acweb.seed, times: acweb.times, build: (window.BUILD || {}).commit, inner: [innerWidth, innerHeight], visible: document.visibilityState })').then(JSON.parse);
  console.log('phonelab: loaded in ' + result.loadS.toFixed(1) + ' s: ' + JSON.stringify(result.page));
  if (mode === 'bench') {
    const limit = Date.now() + Number(args.timeout || 900) * 1000;
    for (;;) {
      const st = await evaluate('acweb.benchState + " " + (acweb.bench ? acweb.bench.rows.length : 0)');
      if (/^done/.test(st)) break;
      if (Date.now() > limit) throw new Error('the benchmark did not finish (' + st + ')');
      await sleep(2000);
    }
    result.bench = await evaluate('JSON.stringify(acweb.bench)').then(JSON.parse);
    const text = await evaluate('document.getElementById("stats").textContent');
    fs.writeFileSync(path.join(args.out, 'bench.txt'), text + '\n');
    console.log(text);
    await shot('bench.png');
  } else {
    await evaluate('__lab.on = true; 1');
    const samples = [];
    for (let s = 0; s < seconds; s++) {
      await sleep(1000);
      const v = await evaluate('JSON.stringify({ g: Module._acweb_gametime ? Module._acweb_gametime() : null, rung: acweb.rung, size: acweb.size, box: (document.getElementById("stats") || {}).textContent || "", result: !!acweb.result })').then(JSON.parse);
      const m = /^(\d+) fps\s+([\d.]+) ms \(worst (\d+), engine ([\d.]+)\)/.exec(v.box);
      samples.push({ s: s + 1, g: v.g, rung: v.rung, size: v.size, fps: m ? Number(m[1]) : null, ms: m ? Number(m[2]) : null, worst: m ? Number(m[3]) : null, engine: m ? Number(m[4]) : null });
      if (s === Math.floor(seconds / 2)) await shot('mid.png');
      if (v.result && !args.keepgoing) break;
    }
    const dts = await evaluate('JSON.stringify(__lab.dts.map(function (v) { return Math.round(v * 10) / 10; }))').then(JSON.parse);
    const sorted = dts.slice().sort(function (a, b) { return a - b; }), total = dts.reduce(function (a, b) { return a + b; }, 0);
    const over = function (ms) { return dts.filter(function (v) { return v > ms; }).length; };
    result.frames = { n: dts.length, fpsMean: 1000 * dts.length / total, msMedian: sorted[Math.floor(sorted.length / 2)], fpsP5: 1000 / sorted[Math.floor(sorted.length * 0.95)],
                      over33: over(33.4), over50: over(50), over100: over(100), worst: sorted[sorted.length - 1] };
    // the slow frames: is the time the page's own (inside the callbacks) or the GPU's / the browser's?
    const cbs = await evaluate('JSON.stringify(__lab.cbs.map(function (v) { return Math.round(v * 10) / 10; }))').then(JSON.parse);
    const med = function (a) { const b = a.slice().sort(function (x, y) { return x - y; }); return b.length ? b[Math.floor(b.length / 2)] : null; };
    const slowAt = dts.map(function (v, i) { return v > 45 ? i : -1; }).filter(function (i) { return i >= 0; });
    // (a frame's callbacks run at its start: the time before frame i is shown is spent in callback i - 1 or i)
    result.slow = { n: slowAt.length, cbMedianAll: med(cbs), cbMedianSlow: med(slowAt.map(function (i) { return Math.max(cbs[i], cbs[i - 1] || 0); })),
                    slowWithLongCb: slowAt.filter(function (i) { return Math.max(cbs[i], cbs[i - 1] || 0) > 25; }).length };
    console.log('phonelab: slow frames (> 45 ms): ' + JSON.stringify(result.slow));
    fs.writeFileSync(path.join(args.out, 'callbacks.json'), JSON.stringify(cbs));
    result.ladder = await evaluate('JSON.stringify(acweb.autoQuality || [])').then(JSON.parse);
    result.samples = samples;
    fs.writeFileSync(path.join(args.out, 'frames.json'), JSON.stringify(dts));
    console.log('phonelab: ' + JSON.stringify(result.frames));
    console.log('phonelab: ladder: ' + result.ladder.map(function (q) { return q.t + ' s ' + q.step.slice(0, 30) + ' [' + (q.why || '') + ' ' + q.frameMs + ' ms]'; }).join('; '));
    const eng = samples.filter(function (x) { return x.engine != null; }).map(function (x) { return x.engine; }).sort(function (a, b) { return a - b; });
    if (eng.length) console.log('phonelab: engine ms median ' + eng[Math.floor(eng.length / 2)] + ', rungs seen ' + Array.from(new Set(samples.map(function (x) { return x.rung; }))).join(','));
    await shot('end.png');
  }
  if (args.eval) { result.eval = await evaluate(args.eval); console.log('phonelab: eval: ' + JSON.stringify(result.eval)); }
} catch (e) {
  console.error('phonelab: FAILED: ' + e.message);
  result.error = e.message;
  code = 1;
}
result.console = consoleLines.filter(function (l) { return /ERROR|EXCEPTION|WARN|Scene framebuffer|HDR|auto quality|ACPRELOAD/.test(l) && !/shadow\d+\.png/.test(l); }).slice(0, 200);
result.after = health();
console.log('phonelab: after: ' + JSON.stringify(result.after));
fs.writeFileSync(path.join(args.out, 'phonelab.json'), JSON.stringify(result, null, 1));
ws.close();
if (!args.keep) await fetch('http://127.0.0.1:' + port + '/json/close/' + made.id).catch(function () {});
process.exit(code);
