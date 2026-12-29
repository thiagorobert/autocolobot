#!/usr/bin/env node
// Capture harness for the web build (duel page; works on the battle page too): plays a seeded game in headless
// Chrome WITH THE GPU, freezes it at fixed game times, pins the camera for each reference view, saves a PNG per
// view, and measures the frame rate over a fixed window of game time. No npm dependencies: Node >= 22 (built-in
// WebSocket; the emsdk's node works) and a Chrome binary (puppeteer's cache by default). See README.md here.
//
//   node capture.mjs --site <built site dir> --out <dir> [--shots shots-duel.json] [--seed N] [--res 1920x1080]
//                    [--query 'quality=high&foo=1'] [--fps 20:60] [--to-end] [--discover files.txt]
//                    [--chrome <binary>] [--angle gl-egl|gl|vulkan|swiftshader] [--chrome-flags '...'] [--timeout 600]
//                    [--seek 8] [--label text] [--dump-frames frames.json] [--no-shots] [--pin ex,ey,ez,lx,ly,lz] [--gl-stats]
//                    [--fill] [--cpu-throttle N [--throttle-from game-s | --throttle-late]] [--mobile WxH@DPR] [--page-shot name.png] [--view m]
//                    [--state-at game-s] [--eval file.js] [--cpu-profile out.cpuprofile]
//
//   --cpu-throttle N  the page's thread runs N times slower (DevTools), from 4 game-s before the fps window
//   --frame-delay ms  every frame in the fps window takes that much longer (a busy wait): a slow GPU's frame rate
//   --state-at T      freeze on the step that reaches game-s T, write every object's place and shield (state.json)
//                     and print a hash: one seed must give one state at any frame rate
//
//   --mobile    a phone: viewport WxH in CSS pixels at that devicePixelRatio (a Pixel 8: 412x915@2.625; landscape
//               915x412@2.625), touch and a phone's user agent; implies --fill. --res is then only the fps label.
//   --bench     run the page's own benchmark (?bench=1: every rung of its quality ladder and every costly setting, on
//               one frozen moment of the duel), write bench.json and print the table; nothing else is captured
//   --page-shot a screenshot of the whole page (bar and overlays included) at the end of the run
//
//   --angle     ANGLE backend (default gl-egl: the GPU through EGL, the fastest headless path here, RTX 3090: frame time
//               = the engine's own CPU time. vulkan also uses the GPU but headless Chrome then spends ~25 ms per
//               1080p frame presenting it, so its fps says nothing about the page; swiftshader = no GPU)
//
//   --shots     the reference views (default: shots-duel.json next to this script; its seed/query/fps are the
//               defaults for --seed/--query/--fps)
//   --fps A:B   frame-rate window in game-s (frames while frozen for a shot are left out); "off" = none. Inside it the
//               game runs at the page's own speed; outside it at --seek <speed> (default 8), to get to the shots
//               sooner (the fixed step makes it the same game at any speed). cpuMedianMs = the median time inside
//               the frame callback (simulation steps + issuing the draw calls).
//   --to-end    keep playing until the game ends and record the result (default: stop after the shots and the window)
//   --discover  write the list of files the engine opened under /data (to make a data manifest; build with STAGE_ALL=1)
//
// Out: <out>/<shot>.png, <out>/capture.json (renderer, fps median / 5th percentile, frame count, wire size, shots),
//      <out>/console.log (the page's console: the engine log).
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const a = process.argv[i];
  if (!a.startsWith('--')) { console.error('unexpected argument ' + a); process.exit(2); }
  const k = a.slice(2);
  if (['to-end', 'no-shots', 'no-seed', 'gl-stats', 'fill', 'bench', 'throttle-late'].includes(k)) args[k] = true; else args[k] = process.argv[++i];
}
if (!args.site || !args.out) { console.error('usage: capture.mjs --site <dir> --out <dir> [options] (see the header)'); process.exit(2); }
const spec = JSON.parse(fs.readFileSync(args.shots || path.join(HERE, 'shots-duel.json'), 'utf8'));
const seed = Number(args.seed || spec.seed || 1001);
const [resW, resH] = (args.res || spec.res || '1920x1080').split('x').map(Number);
const query = args.query !== undefined ? args.query : (spec.query || '');
const fpsArg = args.fps || spec.fps || 'off';
const fpsWin = fpsArg === 'off' ? null : fpsArg.split(':').map(Number);
const timeoutS = Number(args.timeout || 600);
const angle = args.angle || 'gl-egl';
const out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });

function findChrome() {
  if (args.chrome) return args.chrome;
  if (process.env.CHROME) return process.env.CHROME;
  const base = path.join(os.homedir(), '.cache/puppeteer/chrome');
  const vers = fs.existsSync(base) ? fs.readdirSync(base).sort() : [];
  for (const v of vers.reverse()) {
    const p = path.join(base, v, 'chrome-linux64/chrome');
    if (fs.existsSync(p)) return p;
  }
  for (const p of ['/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser']) if (fs.existsSync(p)) return p;
  throw new Error('no Chrome found: pass --chrome <binary> or set CHROME');
}

// A static server for the site dir (.wasm as application/wasm), on a free local port.
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.data': 'application/octet-stream' };
const server = http.createServer((req, res) => {
  let rel = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (rel.endsWith('/')) rel += 'index.html';
  const file = path.join(args.site, path.normalize(rel));
  if (!file.startsWith(path.resolve(args.site)) && !file.startsWith(args.site)) { res.writeHead(403).end(); return; }
  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404).end('not found'); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(buf);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const port = server.address().port;

// Chrome, headless, GPU through ANGLE (gl-egl by default), frame rate uncapped so the numbers show headroom.
const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'accap-'));
const chromeArgs = [
  // The page is this build's own, served from 127.0.0.1; Ubuntu 23.10+ blocks Chrome's sandbox (AppArmor user
  // namespaces), so it is off unless CHROME_SANDBOX=1.
  ...(process.env.CHROME_SANDBOX === '1' ? [] : ['--no-sandbox']),
  '--headless=new', '--password-store=basic', '--remote-debugging-port=0', '--user-data-dir=' + profile, '--no-first-run', '--no-default-browser-check',
  '--window-size=' + resW + ',' + (resH + 120), '--hide-scrollbars', '--mute-audio', '--autoplay-policy=no-user-gesture-required',
  '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=' + angle,
  ...(args['chrome-flags'] !== undefined ? args['chrome-flags'].split(' ').filter(Boolean)
      : (angle === 'vulkan' ? ['--enable-features=Vulkan'] : angle === 'swiftshader' ? ['--enable-unsafe-swiftshader'] : ['--use-gl=angle'])),
  '--disable-gpu-vsync', '--disable-frame-rate-limit', '--disable-background-timer-throttling', '--disable-renderer-backgrounding',
  'about:blank',
];
const chrome = spawn(findChrome(), chromeArgs, { stdio: ['ignore', 'ignore', 'pipe'] });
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
  chrome.stderr.on('data', (d) => {
    buf += d;
    const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf);
    if (m) resolve(m[1]);
  });
  chrome.on('exit', (c) => reject(new Error('Chrome exited (' + c + '): ' + buf.slice(-400))));
  setTimeout(() => reject(new Error('Chrome did not start: ' + buf.slice(-400))), 30000);
});

// Minimal DevTools-protocol client.
const ws = new WebSocket(wsUrl);
await new Promise((r, j) => { ws.onopen = r; ws.onerror = () => j(new Error('DevTools socket failed')); });
let nextId = 1;
const pending = new Map();
const consoleLog = fs.createWriteStream(path.join(out, 'console.log'));
ws.onmessage = (ev) => {
  const msg = JSON.parse(ev.data);
  if (msg.id && pending.has(msg.id)) {
    const { resolve, reject } = pending.get(msg.id);
    pending.delete(msg.id);
    if (msg.error) reject(new Error(msg.error.message)); else resolve(msg.result);
  } else if (msg.method === 'Runtime.consoleAPICalled') {
    consoleLog.write(msg.params.args.map((a) => (a.value !== undefined ? String(a.value) : a.description || '')).join(' ') + '\n');
  } else if (msg.method === 'Runtime.exceptionThrown') {
    consoleLog.write('[exception] ' + JSON.stringify(msg.params.exceptionDetails).slice(0, 600) + '\n');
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
const t0 = Date.now();
async function waitFor(expression, what, maxS = timeoutS) {
  const end = Date.now() + maxS * 1000;
  for (;;) {
    const v = await evaluate(expression);
    if (v) return v;
    if (Date.now() > end) throw new Error('timeout waiting for ' + what);
    const st = await evaluate('window.acweb ? window.acweb.state : ""');
    if (st === 'aborted') throw new Error('the engine aborted while waiting for ' + what);
    await sleep(100);
  }
}

await cdp('Page.enable');
await cdp('Runtime.enable');
const mobile = args.mobile ? /^(\d+)x(\d+)@([\d.]+)$/.exec(args.mobile) : null;
if (args.mobile && !mobile) { console.error('--mobile WxH@DPR'); process.exit(2); }
if (mobile) {
  args.fill = true;
  await cdp('Emulation.setDeviceMetricsOverride', { width: Number(mobile[1]), height: Number(mobile[2]), deviceScaleFactor: Number(mobile[3]), mobile: true,
    screenOrientation: Number(mobile[1]) > Number(mobile[2]) ? { type: 'landscapePrimary', angle: 90 } : { type: 'portraitPrimary', angle: 0 } });
  await cdp('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
  await cdp('Emulation.setUserAgentOverride', { userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36',
    platform: 'Linux armv81', userAgentMetadata: { platform: 'Android', platformVersion: '14', architecture: '', model: 'Pixel 8a', mobile: true } });
} else {
  await cdp('Emulation.setDeviceMetricsOverride', { width: resW, height: resH + 120, deviceScaleFactor: 1, mobile: false });
}
// Before any page script: record every animation frame (time, frozen or not, game time), and (--discover) every
// file the engine opens.
await cdp('Page.addScriptToEvaluateOnNewDocument', { source: `
  window.__cap = { frames: [], opened: {}, openLog: [], seeking: false };
  // the page's hints (the free camera's "Tab: fly the camera yourself") stay out of the reference pictures
  document.addEventListener('DOMContentLoaded', function () {
    const st = document.createElement('style');
    st.textContent = '#hint, #camChip, #camHelp { display: none !important; }';
    document.head.appendChild(st);
  });
  (function () {
    const raf = window.requestAnimationFrame.bind(window);
    window.requestAnimationFrame = function (cb) {
      return raf(function (t) {
        const c0 = performance.now();
        cb(t);
        // --frame-delay ms: every frame takes that much longer (a busy wait, in the fps window only): frames as slow as
        // a slow GPU's at an exact rate, to see what the game's pace does at 15, 10 or 5 frames per second
        if (${Number(args['frame-delay'] || 0)} > 0 && window.__cap.lastT !== t && window.acweb && window.acweb.levelLoaded && !window.__cap.seeking) {
          const until = performance.now() + ${Number(args['frame-delay'] || 0)};
          while (performance.now() < until) { /* wait */ }
        }
        const c1 = performance.now();
        const a = window.acweb, m = window.__capModule;
        // one entry per animation frame (every callback of a frame gets the same timestamp t)
        const fr = window.__cap.frames;
        if (window.__cap.lastT === t && fr.length) { fr[fr.length - 1][3] += c1 - c0; return; }
        window.__cap.lastT = t;
        if (window.__cap.gl && a && a.levelLoaded && a.frozenAt == null && !window.__cap.seeking) window.__cap.glFrames = (window.__cap.glFrames || 0) + 1;
        if (a && a.levelLoaded && m && m._acweb_gametime) fr.push([c1, a.frozenAt == null && !window.__cap.seeking ? 0 : 1, m._acweb_gametime(), c1 - c0]);
      });
    };
    // --gl-stats: what the engine sends to WebGL per frame (calls and amounts: vertices, bytes), outside the seeking
    if (${args['gl-stats'] ? 'true' : 'false'}) {
      const st = window.__cap.gl = {}, P = WebGL2RenderingContext.prototype;
      const on = function () { const a = window.acweb; return a && a.levelLoaded && a.frozenAt == null && !window.__cap.seeking; };
      const wrap = function (obj, name, amount) {
        const f = obj[name];
        if (typeof f !== 'function') return;
        obj[name] = function () {
          if (on()) { const e = st[name] || (st[name] = [0, 0]); e[0]++; if (amount) e[1] += amount.apply(null, arguments) || 0; }
          return f.apply(this, arguments);
        };
      };
      const bytes = function (t, d, u, so, len) { return typeof d === 'number' ? d : len || (d && d.byteLength) || 0; };
      const hist = window.__cap.glHist = {};     // drawArrays by "mode:vertex count"
      wrap(P, 'drawArrays', function (m, f, c) { const k = m + ':' + c; hist[k] = (hist[k] || 0) + 1; return c; });
      wrap(P, 'drawElements', function (m, c) { return c; });
      wrap(P, 'drawArraysInstanced', function (m, f, c, n) { return c * n; });
      wrap(P, 'drawElementsInstanced', function (m, c, t, o, n) { return c * n; });
      wrap(P, 'bufferData', bytes);
      wrap(P, 'bufferSubData', function (t, o, d, so, len) { return len || (d && d.byteLength) || 0; });
      for (const n of ['texImage2D', 'texSubImage2D', 'clear', 'useProgram', 'bindFramebuffer', 'blitFramebuffer', 'readPixels', 'getError', 'getParameter',
                       'finish', 'flush', 'bindTexture', 'bindVertexArray', 'uniform1i', 'uniform1f', 'uniform2fv', 'uniform3fv', 'uniform4f', 'uniform4fv', 'uniformMatrix4fv',
                       'enable', 'disable', 'viewport', 'generateMipmap', 'isEnabled']) wrap(P, n);
      // every other call is counted too (the total is what a slow CPU pays for)
      const named = new Set(['drawArrays', 'drawElements', 'drawArraysInstanced', 'drawElementsInstanced', 'bufferData', 'bufferSubData', 'texImage2D', 'texSubImage2D', 'clear', 'useProgram', 'bindFramebuffer', 'blitFramebuffer', 'readPixels', 'getError', 'getParameter',
                       'finish', 'flush', 'bindTexture', 'bindVertexArray', 'uniform1i', 'uniform1f', 'uniform2fv', 'uniform3fv', 'uniform4f', 'uniform4fv', 'uniformMatrix4fv',
                       'enable', 'disable', 'viewport', 'generateMipmap', 'isEnabled']);
      for (const n of Object.getOwnPropertyNames(P)) {
        if (named.has(n) || n === 'constructor') continue;
        const d = Object.getOwnPropertyDescriptor(P, n);
        if (d && typeof d.value === 'function') wrap(P, n);
      }
      // rare, costly calls after the level has loaded (first-use work that shows as a hitch): [game-s, call, detail]
      const ev = window.__cap.glEvents = [];
      const rare = function (name, detail) {
        const f = P[name];
        P[name] = function () {
          const a = window.acweb, m = window.__capModule;
          if (a && a.levelLoaded && ev.length < 5000) {
            const d = detail ? detail.apply(null, arguments) : '';
            if (d !== null) ev.push([Math.round(m._acweb_gametime() * 10) / 10, name, d]);
          }
          return f.apply(this, arguments);
        };
      };
      for (const n of ['compileShader', 'linkProgram', 'renderbufferStorageMultisample', 'renderbufferStorage', 'texStorage2D', 'compressedTexImage2D']) rare(n);
      rare('texImage2D', function (t, l, i, w, h) { return l === 0 ? w + 'x' + h : null; });
      rare('texSubImage2D', function (t, l, x, y, w, h) { return w + 'x' + h; });
      rare('generateMipmap');
      rare('bufferSubData', function (t, o, d, so, len) { const n = len || (d && d.byteLength) || 0; return n >= 100000 ? n : null; });
      rare('bufferData', function (t, d, u, so, len) { const n = typeof d === 'number' ? d : len || (d && d.byteLength) || 0; return n >= 16384 ? n : null; });
      const getExt = P.getExtension;
      P.getExtension = function (name) {
        const e = getExt.apply(this, arguments);
        if (e && name === 'WEBGL_multi_draw' && !e.__capWrapped) {
          e.__capWrapped = true;
          const sum = function (list, off, n) { let t = 0; for (let i = 0; i < n; i++) t += list[off + i]; return t; };
          wrap(e, 'multiDrawArraysWEBGL', function (m, firsts, fo, counts, co, n) { return sum(counts, co, n); });
          wrap(e, 'multiDrawElementsWEBGL', function (m, counts, co, t, offs, oo, n) { return sum(counts, co, n); });
        }
        return e;
      };
    }
    let mod;
    Object.defineProperty(window, 'Module', { configurable: true, enumerable: true,
      get: function () { return mod; },
      set: function (m) {
        mod = m; window.__capModule = m;
        if (m && m.preRun && ${args.discover ? 'true' : 'false'}) m.preRun.push(function (mm) {
          const open = mm.FS.open;
          mm.FS.open = function (p) { if (typeof p === 'string') { window.__cap.opened[p] = 1; window.__cap.openLog.push([Math.round(performance.now() * 10) / 10, p]); } return open.apply(this, arguments); };
        });
      } });
  })();` });

// --fill: no fixed resolution; the page sizes the canvas to the window (--res + its status line), as for a visitor,
// so its render scale and automatic quality are free to act. --cpu-throttle N: the page's thread runs N times slower.
// --no-seed: the address names no seed (and --query should name no variant): the page's featured game (int19)
const url = 'http://127.0.0.1:' + port + '/?' + (args['no-seed'] ? 'x=1' : 'seed=' + seed) + (args.fill ? '' : '&res=' + resW + 'x' + resH) + (args.bench ? '&bench=1' : '') + (query ? '&' + query : '');
console.log('capture: ' + url + ' -> ' + out);
await cdp('Page.navigate', { url });
await waitFor('window.acweb && window.acweb.levelLoaded', 'the level to load', 180);
if (args.bench) {
  await waitFor('acweb.bench && acweb.bench.done', 'the benchmark', timeoutS);
  const bench = JSON.parse(await evaluate('JSON.stringify(acweb.bench)'));
  bench.url = url; bench.loadavg = os.loadavg(); bench.cpuThrottle = args['cpu-throttle'] || null;
  fs.writeFileSync(path.join(out, 'bench.json'), JSON.stringify(bench, null, 1));
  console.log(await evaluate('document.getElementById("stats").textContent'));
  if (args['page-shot']) fs.writeFileSync(path.join(out, args['page-shot']), Buffer.from((await cdp('Page.captureScreenshot', { format: 'png' })).data, 'base64'));
  consoleLog.end(); cleanup(); process.exit(0);
}
// --eval file.js: run the file's expression in the page once the level has loaded (a promise is awaited), print what
// it returns and stop. For tests of the page's own logic (e.g. the quality ladder through acweb.ladderFeed).
if (args.eval) {
  console.log('capture: eval -> ' + await evaluate(fs.readFileSync(args.eval, 'utf8')));
  if (args['page-shot']) fs.writeFileSync(path.join(out, args['page-shot']), Buffer.from((await cdp('Page.captureScreenshot', { format: 'png' })).data, 'base64'));
  consoleLog.end(); cleanup(); process.exit(0);
}
const info = await evaluate('JSON.stringify({ renderer: acweb.renderer, quality: acweb.quality, size: acweb.size, mode: acweb.mode, variant: acweb.variant, seed: acweb.seed, speed: acweb.speed, build: window.ACWEB_BUILD })');
const page = JSON.parse(info);
console.log('capture: renderer ' + page.renderer + ', quality ' + page.quality + ', ' + page.size + ', level loaded after ' + ((Date.now() - t0) / 1000).toFixed(1) + ' s');
if (/swiftshader|llvmpipe/i.test(page.renderer) && angle !== 'swiftshader') console.log('capture: WARNING: software renderer, not the GPU');

// The reference views, grouped by game time (one freeze per time).
// At one freeze the director's own view comes first: the engine's director doesn't run while frozen, so after a
// pinned view the camera would stay where the pin left it.
const isDirector = (x) => (x.cam && x.cam.director ? 0 : 1);
const shots = (args['no-shots'] ? [] : spec.shots || []).slice().sort((a, b) => a.t - b.t || isDirector(a) - isDirector(b));
const D = Math.PI / 180;
function cameraFor(shot, objects) {
  const c = shot.cam || {};
  if (c.director) return null;                       // leave the page's own camera
  if (c.eye && c.look) return { eye: c.eye, look: c.look };
  // target: {team, types: [ObjectType numbers]}: the matching object nearest an enemy (lowest id on a tie)
  const enemies = (o) => objects.filter((e) => e.team > 0 && e.team !== o.team);
  const dist = (a, b) => Math.hypot(a.x - b.x, a.z - b.z);
  const nearest = (o) => enemies(o).reduce((best, e) => (!best || dist(o, e) < dist(o, best) ? e : best), null);
  const cands = objects.filter((o) => (c.target.team === undefined || o.team === c.target.team) && (!c.target.types || c.target.types.includes(o.type)))
    .map((o) => ({ o, e: nearest(o) })).sort((a, b) => (a.e ? dist(a.o, a.e) : 1e9) - (b.e ? dist(b.o, b.e) : 1e9) || a.o.id - b.o.id);
  if (!cands.length) return c.fallback ? { eye: c.fallback.eye, look: c.fallback.look, missing: true } : { missing: true };
  const { o, e } = cands[0];
  let az = (c.az || 0) * D;
  if (c.azRel !== undefined && e) az = Math.atan2(e.z - o.z, e.x - o.x) + Math.PI + c.azRel * D;   // 0 = behind the target, looking at its enemy
  const f = c.toEnemy && e ? Math.min(c.toEnemy, 1) : 0;                                           // look-at shifted towards the enemy
  const look = [o.x + (e ? (e.x - o.x) * f : 0), o.y + (e ? (e.y - o.y) * f : 0) + (c.lift === undefined ? 1.5 : c.lift), o.z + (e ? (e.z - o.z) * f : 0)];
  const d = c.dist || 15, p = (c.pitch === undefined ? 15 : c.pitch) * D;
  return { eye: [look[0] + Math.cos(az) * d * Math.cos(p), look[1] + d * Math.sin(p), look[2] + Math.sin(az) * d * Math.cos(p)], look, target: o.id };
}
async function frames(n) {
  await evaluate('new Promise(function (r) { var n = ' + n + '; (function f() { if (n-- <= 0) r(1); else requestAnimationFrame(f); })(); })');
}
// Seeking: outside the fps window the game runs at --seek speed (default 8; the fixed step makes it the same game),
// inside it at the page's own speed. A watcher in the page switches at the window's edges.
const seekSpeed = Number(args.seek || spec.seek || 8);
await evaluate(`(function () {
  const win = ${JSON.stringify(fpsWin)}, seek = ${seekSpeed}, own = acweb.speed || 4, m = __capModule;
  if (!m._acweb_speed) return 0;
  setInterval(function () {
    const t = m._acweb_gametime();
    const inWin = win && t >= win[0] - 1.5 && t <= win[1] + 0.5;
    const want = inWin ? own : seek;
    if (window.__cap.speed !== want) { window.__cap.speed = want; m._acweb_speed(want); }
    window.__cap.seeking = !inWin;
  }, 20);
  return 1; })()`);
// --cpu-throttle N: from 4 game-s before the fps window (or from the loaded level when there is none). Not during the
// load or the seek to the window: DevTools throttling makes the load take many minutes, which no real slow CPU does.
let throttleTimer = null;
if (args['cpu-throttle'] && !args['throttle-late']) {
  const from = args['throttle-from'] !== undefined ? Number(args['throttle-from']) : (fpsWin ? fpsWin[0] - 4 : 0);
  throttleTimer = setInterval(async function () {
    try {
      if (Number(await evaluate('__capModule._acweb_gametime()')) < from) return;
      clearInterval(throttleTimer); throttleTimer = null;
      await cdp('Emulation.setCPUThrottlingRate', { rate: Number(args['cpu-throttle']) });
    } catch (e) { /* the page is closing */ }
  }, 100);
}
// --cpu-profile file: Chrome's sampling profiler over the whole run after the load (0.2 ms samples); profile.py reads it
if (args['cpu-profile']) {
  await cdp('Profiler.enable');
  await cdp('Profiler.setSamplingInterval', { interval: 200 });
  await cdp('Profiler.start');
}
// --pin ex,ey,ez,lx,ly,lz: the camera stays there for the whole run (metres), e.g. to time one view
if (args.pin) await evaluate('__capModule._acweb_camera(1,' + args.pin.split(',').map(Number).join(',') + '); 1');
// --view m: how far the view reaches (the free camera's 1300 m; the director's shots see 600)
if (args.view) await evaluate('__capModule._acweb_deepview && __capModule._acweb_deepview(' + Number(args.view) + '); 1');
// --throttle-late: --cpu-throttle only once the level has loaded (throttled from the start, the load takes minutes)
if (args['cpu-throttle'] && args['throttle-late']) await cdp('Emulation.setCPUThrottlingRate', { rate: Number(args['cpu-throttle']) });
const results = [];
const rect = JSON.parse(await evaluate('(function () { var r = document.getElementById("canvas").getBoundingClientRect(); return JSON.stringify({ x: r.x, y: r.y, width: r.width, height: r.height }); })()'));
let i = 0;
while (i < shots.length) {
  const t = shots[i].t;
  await evaluate('acweb.frozenAt = null; __capModule._acweb_freeze_at(' + t + '); __capModule._acweb_freeze(0); 1');
  const got = await waitFor('acweb.frozenAt != null || acweb.result != null', 'game time ' + t);
  const ended = await evaluate('acweb.frozenAt == null');
  const objects = JSON.parse(await evaluate('__capModule._acweb_objects(), JSON.stringify(__capModule.acwebObjects)'));
  for (; i < shots.length && shots[i].t === t; i++) {
    const shot = shots[i];
    const cam = ended ? { missing: true } : cameraFor(shot, objects);
    if (cam && cam.eye) await evaluate('__capModule._acweb_camera(1,' + cam.eye.concat(cam.look).join(',') + '); 1');
    else await evaluate('__capModule._acweb_camera(0,0,0,0,0,0,0); 1');
    await frames(4);
    const png = await cdp('Page.captureScreenshot', { format: 'png', clip: { x: rect.x, y: rect.y, width: rect.width, height: rect.height, scale: 1 } });
    const file = shot.name + '.png';
    fs.writeFileSync(path.join(out, file), Buffer.from(png.data, 'base64'));
    results.push({ name: shot.name, t, file, gameTime: await evaluate('__capModule._acweb_gametime()'), cam, ended });
    console.log('capture: ' + file + ' at t=' + t + (cam && cam.missing ? ' (target missing)' : '') + (ended ? ' (the game had ended)' : ''));
  }
  await evaluate('__capModule._acweb_camera(0,0,0,0,0,0,0); 1');
}
await evaluate('acweb.frozenAt = null; __capModule._acweb_freeze(0); 1');

// Play on to the end of the fps window (or the end of the game).
const until = args['to-end'] && !args['state-at'] ? Infinity : (fpsWin ? fpsWin[1] : 0);
await waitFor('acweb.result != null || __capModule._acweb_gametime() >= ' + (until === Infinity ? '1e12' : until + 0.5), 'the end of the run');
if (args['cpu-profile']) fs.writeFileSync(args['cpu-profile'], JSON.stringify((await cdp('Profiler.stop')).profile));
if (args['cpu-throttle'] && fpsWin) { if (throttleTimer) clearInterval(throttleTimer); await cdp('Emulation.setCPUThrottlingRate', { rate: 1 }); }
const fr = JSON.parse(await evaluate('JSON.stringify(__cap.frames)'));
if (args['dump-frames']) fs.writeFileSync(args['dump-frames'], JSON.stringify(fr));   // [time ms, frozen/seeking, game-s, callback ms] per frame
let fps = null;
if (fpsWin) {
  const dts = [];
  for (let k = 1; k < fr.length; k++) {
    const a = fr[k - 1], b = fr[k];
    if (a[1] || b[1] || a[2] < fpsWin[0] || b[2] > fpsWin[1]) continue;
    dts.push(b[0] - a[0]);
  }
  dts.sort((x, y) => x - y);
  const q = (p) => dts.length ? dts[Math.min(dts.length - 1, Math.floor(p * dts.length))] : NaN;
  const cpu = fr.filter((f) => !f[1] && f[2] >= fpsWin[0] && f[2] <= fpsWin[1]).map((f) => f[3]).sort((x, y) => x - y);
  const r1 = (x) => Math.round(x * 10) / 10;
  const total = dts.reduce((x, y) => x + y, 0);
  // meanFps = frames per second of wall time: the honest figure on a software renderer, where most frames return at
  // once (the GL commands are queued) and every few block for the lot, so the median flatters it
  fps = { window: fpsWin, frames: dts.length, meanFps: r1(1000 * dts.length / Math.max(total, 1e-6)), medianFps: r1(1000 / q(0.5)), p5Fps: r1(1000 / q(0.95)), p1Fps: r1(1000 / q(0.99)),
          medianMs: Math.round(q(0.5) * 100) / 100, p95Ms: Math.round(q(0.95) * 100) / 100, maxMs: r1(dts[dts.length - 1]),
          cpuMedianMs: Math.round((cpu[Math.floor(cpu.length / 2)] || 0) * 100) / 100, speed: page.speed };
  // pace: game-s per wall-s over the window / the page's speed (1 = on time, under 1 = slow motion); hitches: frames
  // over 33 and over 100 ms; cpuMeanMs: mean time inside the frame callbacks
  let game = 0;
  for (let k = 1; k < fr.length; k++) {
    const a = fr[k - 1], b = fr[k];
    if (!(a[1] || b[1] || a[2] < fpsWin[0] || b[2] > fpsWin[1])) game += b[2] - a[2];   // the same frame pairs as dts (none frozen for a shot)
  }
  fps.pace = Math.round(game / Math.max(total / 1000, 1e-6) / (page.speed || 1) * 1000) / 1000;
  fps.wallS = r1(total / 1000);
  fps.over33 = dts.filter((d) => d > 33.4).length; fps.over100 = dts.filter((d) => d > 100).length;
  fps.cpuMeanMs = Math.round(cpu.reduce((x, y) => x + y, 0) / Math.max(cpu.length, 1) * 100) / 100;
}
// --state-at T: play on to game-s T, freeze on the step that reaches it and write every object's place and shield
// (state.json) with a hash: the same seed must give the same state whatever the frame rate.
let state = null;
if (args['state-at']) {
  await evaluate('acweb.frozenAt = null; __capModule._acweb_freeze_at(' + Number(args['state-at']) + '); 1');
  await waitFor('acweb.frozenAt != null || acweb.result != null', 'game time ' + args['state-at']);
  const objs = await evaluate('__capModule._acweb_objects(), JSON.stringify(__capModule.acwebObjects)');
  const { createHash } = await import('node:crypto');
  state = { at: Number(args['state-at']), gameTime: await evaluate('__capModule._acweb_gametime()'), objects: JSON.parse(objs).length, sha1: createHash('sha1').update(objs).digest('hex') };
  fs.writeFileSync(path.join(out, 'state.json'), objs);
  console.log('capture: state at game-s ' + state.gameTime + ': ' + state.objects + ' objects, sha1 ' + state.sha1);
  await evaluate('acweb.frozenAt = null; __capModule._acweb_freeze(0); 1');
  if (args['to-end']) await waitFor('acweb.result != null', 'the end of the game');
}
let glStats = null;
if (args['gl-stats']) {
  const g = JSON.parse(await evaluate('JSON.stringify({ gl: __cap.gl, n: __cap.glFrames || 0 })'));
  glStats = { frames: g.n, perFrame: {} };
  for (const [k, v] of Object.entries(g.gl)) glStats.perFrame[k] = [Math.round(v[0] / Math.max(g.n, 1) * 10) / 10, Math.round(v[1] / Math.max(g.n, 1))];
  const hist = Object.entries(JSON.parse(await evaluate('JSON.stringify(__cap.glHist)'))).map(([k, v]) => [k, Math.round(v / Math.max(g.n, 1) * 10) / 10]).sort((x, y) => y[1] - x[1]);
  glStats.drawArraysByModeAndCount = hist.slice(0, 25);
  console.log('capture: drawArrays per frame by mode:vertices (top 25 of ' + hist.length + '): ' + hist.slice(0, 25).map((h) => h[0] + ' x' + h[1]).join(', '));
  glStats.events = JSON.parse(await evaluate('JSON.stringify(__cap.glEvents)')).filter((e) => e[2] !== null);
  glStats.callsPerFrame = Math.round(Object.values(g.gl).reduce((t, v) => t + v[0], 0) / Math.max(g.n, 1));
  const top = Object.entries(glStats.perFrame).sort((x, y) => y[1][0] - x[1][0]).filter((e) => e[1][0] >= 0.05 || e[1][1] > 0);
  console.log('capture: WebGL per frame over ' + g.n + ' frames: ' + glStats.callsPerFrame + ' calls; [calls, amount]: ' + JSON.stringify(Object.fromEntries(top)));
}
if (args['page-shot']) {
  const png = await cdp('Page.captureScreenshot', { format: 'png' });
  fs.writeFileSync(path.join(out, args['page-shot']), Buffer.from(png.data, 'base64'));
}
const end = JSON.parse(await evaluate('JSON.stringify({ result: acweb.result, gameSeconds: acweb.gameSeconds, duel: acweb.duel, rtf: acweb.rtf, state: acweb.state, size: acweb.size, scale: acweb.scale, look: acweb.look, post: acweb.post, autoQuality: acweb.autoQuality, preset: acweb.preset, phone: acweb.phone, auto: acweb.auto, rung: acweb.rung, times: acweb.times, warmMs: acweb.warmMs })'));
if (end.autoQuality && end.autoQuality.length) console.log('capture: auto quality steps: ' + end.autoQuality.map((q) => q.step + ' (at ' + q.frameMs + ' ms)').join('; ') + ' -> ' + end.size);
if (args.discover) {
  // every open with its time (ms since the page opened): the gap to the next open is roughly what the file cost to load
  fs.writeFileSync(args.discover + '.times.json', await evaluate('JSON.stringify(__cap.openLog)'));
  const opened = Object.keys(JSON.parse(await evaluate('JSON.stringify(__cap.opened)'))).filter((p) => p.startsWith('/data/')).map((p) => p.slice(6)).sort();
  fs.writeFileSync(args.discover, opened.join('\n') + '\n');
  console.log('capture: ' + opened.length + ' files opened under /data -> ' + args.discover);
}
const build = page.build || {};
const summary = { label: args.label || null, url, seed, res: resW + 'x' + resH, angle, renderer: page.renderer, quality: page.quality, mode: page.mode,
                  variant: page.variant, speed: page.speed, glStats, commit: build.commit, dirty: build.dirty, wireMB: build.wireMB, sizes: build.sizes,
                  fps, state, loadavg: os.loadavg().map((x) => Math.round(x * 100) / 100), shots: results, end, wallSeconds: Math.round((Date.now() - t0) / 100) / 10 };
fs.writeFileSync(path.join(out, 'capture.json'), JSON.stringify(summary, null, 1));
console.log('capture: ' + (fps ? 'fps median ' + fps.medianFps + ', mean ' + fps.meanFps + ', 5th percentile ' + fps.p5Fps + ' (' + fps.frames + ' frames, game-s ' + fpsWin.join('-') + ', ' + resW + 'x' + resH + ', uncapped); pace ' + fps.pace + ', frames over 33 ms ' + fps.over33 + ', over 100 ms ' + fps.over100 + ', worst ' + fps.maxMs + ' ms, in the frame callback median ' + fps.cpuMedianMs + ' / mean ' + fps.cpuMeanMs + ' ms' : 'no fps window')
  + '; wire ' + (build.wireMB || '?') + ' MB; ' + results.length + ' shots; ' + summary.wallSeconds + ' s');
consoleLog.end();
cleanup();
process.exit(0);
