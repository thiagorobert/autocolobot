#!/usr/bin/env node
// Flash detector: does a page show single frames that do not belong (a white flash, a frame from another camera,
// a blank canvas after a resize)? It looks at every frame the engine's canvas holds when the browser takes it, for
// --secs seconds, and reports each frame (or run of up to --run frames) that differs from the frames around it while
// those agree with each other. A cut, a camera move or an explosion that lasts are not flashes; a frame that comes
// and goes is.
//
//   node flicker.mjs --site <built page dir> --out <dir> --playwright <dir with node_modules/playwright-core>
//        [--browser chrome|firefox] [--browsers <PLAYWRIGHT_BROWSERS_PATH>] [--secs 90] [--query 'seed=1001&..']
//        [--res 1280x720] [--drive none|free|free-far|follow] [--drive-at 12] [--headed 1] [--record 1] [--thr 5] [--run 3]
//        [--allow <n>] [--page stage.html]
//   node flicker.mjs --video <file> --out <dir> [--thr 5] [--run 3]      a screen recording, the same detector
//   node flicker.mjs --samples <dir of an earlier run> --out <dir>      its samples through the detector again
//
// How a frame is read: requestAnimationFrame is wrapped in every document of the page (the live page's stage is a
// frame of its own); after the last callback of a browser frame the canvas is drawn into a 32x18 2D canvas and read
// back: what the compositor is about to take. With it: the canvas's size, the engine's camera (acweb_camera_get),
// the free camera's own numbers (acweb.cam), the game clock, the quality rung, and every console line, all on one
// clock (ms since the epoch). The picture is kept as a 16x9 grid of brightness.
//
// A flash: frames i..i+L-1 (L <= --run) where every one differs from frame i-1 by at least --thr (mean absolute
// difference of the grid, 0-255) and frame i+L differs from frame i-1 by less than a third of that. Each is listed
// with what happened within 250 ms before it (a canvas resize, a rung step, a camera mode change, console lines) and
// whether the engine's camera jumped and came back with it ("camera": the eye or the view direction left its path
// for those frames only). Two kinds are listed but not counted: "shake" (the camera within 0.3 m and 0.5 degrees and
// the brightness the same: the explosion shake over a detailed view) and "steering" (the free camera is where the
// page put it and someone turned back). Next to the flashes, "camera" lines: frames whose engine camera is not where its owner put
// it, whatever the picture shows (free / follow camera: the eye more than 0.3 m from the page's own numbers of that
// frame and of the four before, in that frame alone; the
// director: the eye or the view direction gone for one frame and back). Both count.
//
// A flash that depends on which simulation step is the last before a frame is drawn shows in some runs only (the
// duel runs ~7 steps per frame at speed 2). --query 'speed=0.25' draws nearly every step: such a flash then shows
// every time (the 2026-12-23 one: at game time 3 s + n x 8 s, so three in 90 s; its second form, the explosion camera
// when the selected unit is destroyed: the live site's stage.html with variant=long-quick-AR&seed=2106 at 88.5 s).
//
// --drive free: after --drive-at seconds of the level, Tab (the free camera), then keys held and the mouse dragged
// in changing directions, as someone flying it. free-far: the same with a longer mouse path per frame. follow: N
// (follow a unit) and orbit it. Input goes through the browser's own input pipeline (DevTools / juggler), not
// through the page's script.
// --page <file>: another page of the site than index.html (the live site's stage.html is the duel page with the
// table's games: --page stage.html --query 'variant=long-quick-AR&seed=2106').
// --headed 1: a window on $DISPLAY (a private Xvfb, never the desk's display); --record 1 records that display
// with ffmpeg at 60 frames/s next to the in-page samples and runs the detector on the recording too (what was
// presented, the page around the canvas included).
// Out: flicker.json (summary, flashes, camera lines, canvas sizes and rung steps with their times), samples-<n>.json
// (every frame: time, grid, canvas size, cameras, game time, rung), console.log. Exit 1 if flashes + camera lines
// are more than --allow (default 0).
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { createRequire } from 'node:module';

const args = {};
for (let i = 2; i < process.argv.length; i++) { const k = process.argv[i].replace(/^--/, ''); args[k] = process.argv[++i]; }
if (!args.out || (!args.video && !args.samples && (!args.site || !args.playwright))) { console.error('usage: flicker.mjs --site <dir> --out <dir> --playwright <dir> [options] | --video <file> --out <dir> (see the header)'); process.exit(2); }
const out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });
const THR = Number(args.thr || 5), RUN = Number(args.run || 3), SECS = Number(args.secs || 90), ALLOW = Number(args.allow || 0);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// ---- the detector ---------------------------------------------------------------------------------------------
// frames: [{ t (ms), g (Uint8Array, GW*GH), cam: [ex, ey, ez, lx, ly, lz] | null, w, h, ... }]
const GW = 16, GH = 9;
const gridDiff = (a, b) => { let s = 0; for (let i = 0; i < a.length; i++) s += Math.abs(a[i] - b[i]); return s / a.length; };
const mean = (a) => { let s = 0; for (let i = 0; i < a.length; i++) s += a[i]; return s / a.length; };
const white = (a) => { let n = 0; for (let i = 0; i < a.length; i++) if (a[i] >= 235) n++; return n / a.length; };
function camDiff(a, b) {   // [metres the eye moved, degrees the view direction turned]
  if (!a || !b) return null;
  const d = (c) => { const v = [c[3] - c[0], c[4] - c[1], c[5] - c[2]], l = Math.hypot(v[0], v[1], v[2]) || 1; return [v[0] / l, v[1] / l, v[2] / l]; };
  const da = d(a), db = d(b);
  const dot = Math.min(1, Math.max(-1, da[0] * db[0] + da[1] * db[1] + da[2] * db[2]));
  return [Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]), Math.acos(dot) * 180 / Math.PI];
}
// How far the engine's eye is from where the free / follow camera put it: from the page's own numbers of this frame
// or of one of the four before (the engine takes a pose with its next simulation step: a frame late at speed 2,
// more when frames outnumber steps, speed=0.25). null without those numbers.
function ownOff(frames, i) {
  const f = frames[i];
  if (!f.cam || !f.own) return null;
  let best = Infinity;
  for (let j = i; j >= Math.max(0, i - 4); j--) { const o = frames[j].own; if (!o || frames[j].mode !== f.mode) break; best = Math.min(best, Math.hypot(f.cam[0] - o[0], f.cam[1] - o[1], f.cam[2] - o[2])); }
  return best;
}
function detect(frames, events) {
  const flashes = [];
  let i = 1;
  while (i < frames.length - 1) {
    let hit = null;
    const before = frames[i - 1];
    for (let L = 1; L <= RUN && i + L < frames.length; L++) {
      let lo = Infinity, hi = 0;
      for (let j = i; j < i + L; j++) { const d = gridDiff(before.g, frames[j].g); lo = Math.min(lo, d); hi = Math.max(hi, d); }
      if (lo < THR) break;
      const back = gridDiff(before.g, frames[i + L].g);
      if (back < lo / 3) { hit = { L: L, diff: hi, back: back }; break; }
    }
    if (!hit) { i++; continue; }
    const f = frames[i], after = frames[i + hit.L];
    const fl = {
      frame: i, t: f.t, s: Math.round((f.t - frames[0].t) / 10) / 100, frames: hit.L, diff: Math.round(hit.diff * 10) / 10, back: Math.round(hit.back * 10) / 10,
      brightness: [Math.round(mean(before.g)), Math.round(mean(f.g)), Math.round(mean(after.g))],
      white: [Math.round(white(before.g) * 100), Math.round(white(f.g) * 100), Math.round(white(after.g) * 100)],
    };
    if (f.gt !== undefined) fl.gameTime = f.gt;
    if (f.w) { fl.canvas = [before.w + 'x' + before.h, f.w + 'x' + f.h, after.w + 'x' + after.h]; }
    if (f.mode) fl.cameraMode = f.mode;
    if (f.rung !== undefined) fl.rung = f.rung;
    const cd = camDiff(before.cam, f.cam), cb = camDiff(before.cam, after.cam);
    fl.kind = 'picture';
    if (cd) {
      fl.cameraJump = { eyeM: Math.round(cd[0] * 100) / 100, turnDeg: Math.round(cd[1] * 100) / 100, backEyeM: Math.round(cb[0] * 100) / 100, backTurnDeg: Math.round(cb[1] * 100) / 100 };
      fl.cam = [before.cam, f.cam, after.cam].map((c) => c.map((v) => Math.round(v * 100) / 100));
      const steady = cd[0] < 0.3 && cd[1] < 0.5, lit = Math.abs(mean(f.g) - mean(before.g)) >= 3 || Math.abs(white(f.g) - white(before.g)) >= 0.05;
      if (f.mode && f.mode !== 'auto' && f.own && before.own) {
        // the free / follow camera: the page's own numbers say where the eye should be (this frame's or the one before's)
        fl.own = [before.own, f.own, after.own];
        const off = ownOff(frames, i);
        fl.cameraJump.fromOwnM = Math.round(off * 100) / 100;
        // (someone steering who turns back shows a frame unlike its neighbours too: the camera is where they put it)
        fl.kind = off > 0.3 ? 'camera' : steady ? (lit ? 'picture' : 'shake') : 'steering';
      } else {
        fl.kind = (cd[0] > 3 * cb[0] + 0.5 || cd[1] > 3 * cb[1] + 0.5) ? 'camera' : (steady && !lit) ? 'shake' : 'picture';
      }
    }
    // counted: a frame from another camera, or another picture from the same one. Not counted, but listed: the
    // explosion shake (the eye a few centimetres off, the brightness the same) and a steered camera turning back.
    fl.counted = fl.kind === 'camera' || fl.kind === 'picture';
    if (before.w && (before.w !== f.w || before.h !== f.h)) { fl.kind += '+resize'; fl.counted = true; }
    if (f.look) fl.mouseLook = [before.look, f.look, after.look];
    if (events) fl.near = events.filter((e) => e[0] >= f.t - 250 && e[0] <= after.t + 20).map((e) => [Math.round(e[0] - f.t), e[1]]).slice(0, 12);
    flashes.push(fl);
    i += hit.L + 1;
  }
  return flashes;
}
// The camera alone, whatever the picture shows (a jump of a few metres in a calm view changes few cells): a frame
// whose engine camera is not where its owner put it. With the free / follow camera: the eye is more than 0.3 m from
// the page's own numbers (ownOff). With the director: the eye or the view direction leaves
// for one frame and comes back (a cut does not come back).
function poseGlitches(frames, flashes) {
  const out = [], seen = new Set();
  for (const f of flashes) if (f.counted) for (let j = f.frame; j < f.frame + f.frames; j++) seen.add(j);
  for (let i = 1; i < frames.length - 1; i++) {
    const a = frames[i - 1], b = frames[i], c = frames[i + 1];
    if (!a.cam || !b.cam || !c.cam || seen.has(i)) continue;
    let why = null, m = 0, turn = 0;
    if (b.mode && b.mode !== 'auto') {
      // (not the first frames after the camera is taken: the director's step under way still shows, a step's worth)
      if (!b.own || !a.own || a.mode !== b.mode || i < 3 || frames[i - 3].mode !== b.mode) continue;
      m = ownOff(frames, i);
      // (one frame on its own: the explosion shake next to a followed unit holds the eye off for many frames in a row)
      const na = ownOff(frames, i - 1), nc = ownOff(frames, i + 1);
      if (m > 0.3 && m > 3 * Math.max(na || 0, nc || 0) + 0.1) why = 'the engine\'s eye is ' + m.toFixed(2) + ' m from the ' + b.mode + ' camera\'s';
    } else if (a.mode === b.mode && b.mode === c.mode) {
      const d = camDiff(a.cam, b.cam), back = camDiff(a.cam, c.cam);
      m = d[0]; turn = d[1];
      if ((d[0] > 0.5 && d[0] > 4 * back[0] + 0.2) || (d[1] > 2 && d[1] > 4 * back[1] + 0.5)) why = 'the eye went ' + d[0].toFixed(2) + ' m / the view turned ' + d[1].toFixed(1) + ' deg for one frame (after it: ' + back[0].toFixed(2) + ' m / ' + back[1].toFixed(1) + ')';
    }
    if (why) out.push({ frame: i, s: Math.round((b.t - frames[0].t) / 10) / 100, gameTime: b.gt, cameraMode: b.mode, why: why, pictureDiff: Math.round(gridDiff(a.g, b.g) * 10) / 10 });
  }
  return out;
}
function summary(name, frames, flashes) {
  const dts = []; for (let i = 1; i < frames.length; i++) dts.push(frames[i].t - frames[i - 1].t);
  dts.sort((a, b) => a - b);
  const secs = frames.length ? (frames[frames.length - 1].t - frames[0].t) / 1000 : 0;
  return { name: name, frames: frames.length, seconds: Math.round(secs * 10) / 10, fps: secs ? Math.round(frames.length / secs * 10) / 10 : 0,
           frameMsMedian: dts.length ? Math.round(dts[dts.length >> 1] * 10) / 10 : null, frameMsMax: dts.length ? Math.round(dts[dts.length - 1]) : null,
           flashes: flashes.filter((f) => f.counted).length, notCounted: flashes.filter((f) => !f.counted).length, byKind: flashes.reduce((o, f) => { o[f.kind] = (o[f.kind] || 0) + 1; return o; }, {}) };
}
function videoFrames(file) {
  const r = spawnSync('ffmpeg', ['-v', 'error', '-i', file, '-vf', 'scale=' + GW + ':' + GH + ':flags=area,format=gray', '-f', 'rawvideo', '-'], { maxBuffer: 1 << 30 });
  if (r.status !== 0) throw new Error('ffmpeg: ' + String(r.stderr).slice(0, 400));
  const frames = [], n = GW * GH;
  for (let o = 0; o + n <= r.stdout.length; o += n) frames.push({ t: frames.length * 1000 / Number(args.fps || 60), g: new Uint8Array(r.stdout.buffer, r.stdout.byteOffset + o, n) });
  return frames;
}

if (args.samples) {
  // --samples <dir of an earlier run>: its samples through the detector again
  const dir = path.resolve(args.samples), rep = { samples: dir, thr: THR, run: RUN, summary: [], flashes: {}, camera: {} };
  let total = 0;
  for (const file of fs.readdirSync(dir).filter((f) => /^samples-\d+\.json$/.test(f)).sort()) {
    const d = JSON.parse(fs.readFileSync(path.join(dir, file), 'utf8'));
    const frames = d.frames.map((s) => ({ t: s[0], g: new Uint8Array(Buffer.from(s[1], 'hex')), w: s[2], h: s[3], cam: s[4], mode: s[5], own: s[6], gt: s[7], rung: s[8], look: s[9] }));
    const flashes = detect(frames, d.events), name = file.replace(/\.json$/, '');
    rep.summary.push(summary(name, frames, flashes));
    rep.flashes[name] = flashes;
    rep.camera[name] = poseGlitches(frames, flashes);
    rep.summary[rep.summary.length - 1].cameraOnly = rep.camera[name].length;
    total += flashes.filter((f) => f.counted).length + rep.camera[name].length;
  }
  rep.total = total;
  fs.writeFileSync(path.join(out, 'flicker.json'), JSON.stringify(rep, null, 1));
  for (const s of rep.summary) console.log('flicker: ' + JSON.stringify(s));
  console.log('flicker: ' + total + ' flash(es)' + (total > ALLOW ? ' : FAIL' : ' : ok'));
  process.exit(total > ALLOW ? 1 : 0);
}
if (args.video) {
  const frames = videoFrames(path.resolve(args.video));
  const flashes = detect(frames, null);
  const rep = { video: path.resolve(args.video), thr: THR, run: RUN, summary: [summary('video', frames, flashes)], flashes: { video: flashes } };
  fs.writeFileSync(path.join(out, 'flicker.json'), JSON.stringify(rep, null, 1));
  console.log('flicker: ' + JSON.stringify(rep.summary[0]));
  for (const f of flashes) console.log('  flash at ' + f.s + ' s (frame ' + f.frame + '): ' + f.frames + ' frame(s), diff ' + f.diff + ', back ' + f.back + ', brightness ' + f.brightness.join(' > ') + ', white % ' + f.white.join(' > '));
  process.exit(flashes.filter((f) => f.counted).length > ALLOW ? 1 : 0);
}

// ---- the page's side ------------------------------------------------------------------------------------------
const INIT = `(function () {
  if (window.__flk) return;
  const F = window.__flk = { s: [], ev: [], n: 0, blank: 0 };
  const T0 = performance.timeOrigin || (Date.now() - performance.now());
  const now = function () { return T0 + performance.now(); };
  const ev = function (text) { if (F.ev.length < 20000) F.ev.push([Math.round(now() * 10) / 10, String(text).slice(0, 220)]); };
  for (const k of ['log', 'info', 'warn', 'error']) {
    const o = console[k];
    console[k] = function () { try { ev('console.' + k + ': ' + Array.prototype.join.call(arguments, ' ')); } catch (e) { /* ignore */ } return o.apply(console, arguments); };
  }
  for (const k of ['resize', 'blur', 'focus']) window.addEventListener(k, function () { ev('window ' + k + ' ' + innerWidth + 'x' + innerHeight); }, true);
  for (const k of ['visibilitychange', 'fullscreenchange', 'pointerlockchange']) document.addEventListener(k, function () { ev('document ' + k + ' ' + document.visibilityState + (document.fullscreenElement ? ' fullscreen' : '') + (document.pointerLockElement ? ' locked' : '')); }, true);
  for (const k of ['webglcontextlost', 'webglcontextrestored']) document.addEventListener(k, function () { ev(k); }, true);
  let small = null, ctx = null, canvas = null, lastW = 0, lastH = 0, lastMode = null, lastRung = null, look = [0, 0, 0];
  // what the mouse asked of the free camera since the last frame, as the page's own handler reads it
  document.addEventListener('pointermove', function (e) { if (e.pointerType !== 'touch') { look[0] += e.movementX || 0; look[1] += e.movementY || 0; look[2]++; } }, true);
  function sample(ts) {
    if (!canvas) { canvas = document.getElementById('canvas'); if (!canvas || !canvas.getContext) { canvas = null; return; } }
    const M = window.Module, a = window.acweb;
    if (!a || a.state !== 'running' || !M || !M._acweb_gametime) return;
    if (!small) { small = document.createElement('canvas'); small.width = 32; small.height = 18; ctx = small.getContext('2d', { willReadFrequently: true }); }
    let g = '';
    try {
      ctx.drawImage(canvas, 0, 0, 32, 18);
      const d = ctx.getImageData(0, 0, 32, 18).data;
      for (let y = 0; y < 9; y++) for (let x = 0; x < 16; x++) {
        let s = 0;
        for (const o of [0, 1, 32, 33]) { const p = ((y * 2) * 32 + x * 2 + o) * 4; s += 0.2126 * d[p] + 0.7152 * d[p + 1] + 0.0722 * d[p + 2]; }
        const v = Math.round(s / 4); g += (v < 16 ? '0' : '') + v.toString(16);
      }
    } catch (e) { ev('sample failed: ' + e.message); return; }
    let cam = null;
    if (M._acweb_camera_get) { M._acweb_camera_get(); cam = M.acwebCam ? M.acwebCam.slice() : null; }
    const c = a.cam, w = canvas.width, h = canvas.height;
    if (w !== lastW || h !== lastH) { ev('canvas ' + lastW + 'x' + lastH + ' -> ' + w + 'x' + h); lastW = w; lastH = h; }
    if (c && c.mode !== lastMode) { ev('camera mode ' + lastMode + ' -> ' + c.mode); lastMode = c.mode; }
    if (a.rung !== lastRung) { ev('rung ' + lastRung + ' -> ' + a.rung); lastRung = a.rung; }
    F.s.push([Math.round(now() * 10) / 10, g, w, h, cam, c ? c.mode : null, c && c.mode !== 'auto' ? [c.pos[0], c.pos[1], c.pos[2], c.yaw, c.pitch] : null,
              Math.round(M._acweb_gametime() * 1000) / 1000, a.rung, look[2] ? look : null]);
    look = [0, 0, 0];
    F.n++;
  }
  // the last callback of a browser frame: the callbacks queued before the frame began have all run
  const raf = window.requestAnimationFrame.bind(window), caf = window.cancelAnimationFrame.bind(window);
  let queued = new Set(), frameIds = null, ran = 0, frameTs = -1;
  window.requestAnimationFrame = function (cb) {
    const id = raf(function (ts) {
      if (ts !== frameTs) { frameTs = ts; frameIds = queued; queued = new Set(); ran = 0; }
      frameIds.delete(id);
      try { cb(ts); } finally { if (frameIds.size === 0) { try { sample(ts); } catch (e) { ev('sampler: ' + e.message); } } }
    });
    queued.add(id);
    return id;
  };
  window.cancelAnimationFrame = function (id) { queued.delete(id); if (frameIds) frameIds.delete(id); return caf(id); };
  F.drain = function () { const r = { s: F.s, ev: F.ev, href: location.href, n: F.n }; F.s = []; F.ev = []; return r; };
})();`;

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.jpg': 'image/jpeg', '.png': 'image/png', '.ogg': 'audio/ogg' };
const site = path.resolve(args.site);
const server = http.createServer((req, res) => {
  let rel = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (rel.endsWith('/')) rel += 'index.html';
  const file = path.join(site, path.normalize(rel));
  if (!file.startsWith(site)) { res.writeHead(403).end(); return; }
  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404).end('not found'); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': /\.[0-9a-f]{12}\./.test(rel) ? 'max-age=31536000, immutable' : 'no-cache' });
    res.end(buf);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const url = 'http://127.0.0.1:' + server.address().port + '/' + (args.page || '') + (args.query ? '?' + args.query : '');

const res = /^(\d+)x(\d+)$/.exec(args.res || '1280x720');
const W = Number(res[1]), H = Number(res[2]);
const browserName = args.browser || 'chrome', headed = args.headed === '1';
const require = createRequire(path.join(path.resolve(args.playwright), 'x.js'));
if (args.browsers) process.env.PLAYWRIGHT_BROWSERS_PATH = path.resolve(args.browsers);
const pw = require('playwright-core');
const findChrome = () => {
  if (args.chrome || process.env.CHROME) return args.chrome || process.env.CHROME;
  const b = path.join(os.homedir(), '.cache/puppeteer/chrome');
  for (const v of (fs.existsSync(b) ? fs.readdirSync(b).sort() : []).reverse()) { const p = path.join(b, v, 'chrome-linux64/chrome'); if (fs.existsSync(p)) return p; }
  throw new Error('no Chrome found: pass --chrome');
};
if (headed && (!process.env.DISPLAY || process.env.DISPLAY === ':0' || process.env.DISPLAY === ':0.0') && args['allow-desk'] !== '1') { console.error('flicker: --headed wants a private display in $DISPLAY (not :0)'); process.exit(2); }
let browser;
if (browserName === 'firefox') {
  browser = await pw.firefox.launch({ headless: !headed, firefoxUserPrefs: { 'webgl.force-enabled': true, 'layers.acceleration.force-enabled': true, 'dom.gamepad.enabled': true },
                                      args: headed ? ['--width=' + W, '--height=' + (H + 120)] : [] });
} else {
  // (a window on Xvfb: ANGLE on Vulkan keeps the GPU; gl-egl there falls back to Mesa's software renderer)
  const angle = args.angle || (headed ? 'vulkan' : 'gl-egl');
  browser = await pw.chromium.launch({ executablePath: findChrome(), headless: !headed,
    args: ['--no-sandbox', ...(headed ? ['--window-position=0,0', '--window-size=' + W + ',' + (H + 120), '--kiosk'] : ['--headless=new']), '--ignore-gpu-blocklist', '--enable-gpu',
           '--use-angle=' + angle, '--use-gl=angle', '--mute-audio', '--disable-background-timer-throttling', '--disable-renderer-backgrounding'] });
}
const ctxB = await browser.newContext(headed ? { viewport: null } : { viewport: { width: W, height: H + 120 }, deviceScaleFactor: 1 });
await ctxB.addInitScript(INIT);
const page = await ctxB.newPage();
const consoleLog = fs.createWriteStream(path.join(out, 'console.log'));
page.on('console', (m) => consoleLog.write(m.text().slice(0, 500) + '\n'));
page.on('pageerror', (e) => consoleLog.write('[exception] ' + e.message + '\n'));
let rec = null, recFile = null, recT0 = 0;
let done = false;
const finish = async () => { if (done) return; done = true; try { if (rec) rec.kill('SIGINT'); } catch (e) { /* gone */ } try { await browser.close(); } catch (e) { /* gone */ } server.close(); };
process.on('SIGINT', () => { finish().then(() => process.exit(130)); });
process.on('SIGTERM', () => { finish().then(() => process.exit(143)); });

// the documents that hold an engine: the page itself, or the live page's stage frames (a new one per match)
const streams = new Map();   // key -> { frames: [], events: [], href }
async function drain() {
  for (const fr of page.frames()) {
    let r = null;
    try { r = await fr.evaluate('window.__flk && window.__flk.n >= 0 ? window.__flk.drain() : null'); } catch (e) { continue; }
    if (!r || (!r.s.length && !r.ev.length)) continue;
    const key = r.href.replace(/^https?:\/\/[^/]+/, '');
    if (!streams.has(key)) streams.set(key, { frames: [], events: [], href: r.href });
    const st = streams.get(key);
    for (const s of r.s) {
      const g = new Uint8Array(GW * GH);
      for (let i = 0; i < g.length; i++) g[i] = parseInt(s[1].substr(i * 2, 2), 16);
      st.frames.push({ t: s[0], g: g, w: s[2], h: s[3], cam: s[4], mode: s[5], own: s[6], gt: s[7], rung: s[8], look: s[9] });
    }
    for (const e of r.ev) st.events.push(e);
  }
}
const info = async () => {
  for (const fr of page.frames()) {
    try { const r = await fr.evaluate('window.acweb && window.acweb.state ? JSON.stringify({ state: acweb.state, renderer: acweb.renderer, size: acweb.size, rung: acweb.rung, preset: acweb.preset, mode: acweb.cam && acweb.cam.mode, gt: (window.Module && Module._acweb_gametime) ? Module._acweb_gametime() : null }) : null'); if (r) return JSON.parse(r); } catch (e) { /* next */ }
  }
  return null;
};
const engineFrame = () => page.frames().find((f) => streams.has(f.url().replace(/^https?:\/\/[^/]+/, ''))) || page.mainFrame();

console.log('flicker: ' + browserName + ' ' + browser.version() + (headed ? ' (window on ' + process.env.DISPLAY + ')' : ' (headless)') + ' ' + url);
if (headed && args.record === '1') {
  recFile = path.join(out, 'screen.mkv');
  rec = spawn('ffmpeg', ['-v', 'error', '-y', '-f', 'x11grab', '-framerate', '60', '-video_size', W + 'x' + (H + 120), '-i', process.env.DISPLAY, '-c:v', 'libx264', '-preset', 'ultrafast', '-qp', '18', recFile], { stdio: 'ignore' });
  recT0 = Date.now();
}
await page.goto(url);
// wait for the level to run (the samples start there), then watch for --secs
const tLoad = Date.now();
let started = 0;
while (Date.now() - tLoad < 180000) { await sleep(500); await drain(); if ([...streams.values()].some((s) => s.frames.length > 0)) { started = Date.now(); break; } }
if (!started) { console.error('flicker: the level did not start within 180 s: ' + JSON.stringify(await info())); await finish(); process.exit(2); }
const first = await info();
console.log('flicker: running after ' + ((started - tLoad) / 1000).toFixed(1) + ' s: ' + JSON.stringify(first));

// ---- someone flying the camera ----------------------------------------------------------------------------------
const drive = args.drive || 'none', driveAt = Number(args['drive-at'] || 12);
let driving = false, driveLog = [];
async function driver() {
  const far = drive === 'free-far';
  while (Date.now() - started < driveAt * 1000 && !done) await sleep(100);
  if (done) return;
  const box = await engineFrame().evaluate('(function () { const r = document.getElementById("canvas").getBoundingClientRect(); return [r.left, r.top, r.width, r.height]; })()');
  let off = [0, 0];
  const fr = engineFrame();
  if (fr !== page.mainFrame()) { const el = await fr.frameElement(); const bb = await el.boundingBox(); off = [bb.x, bb.y]; }
  const cx = off[0] + box[0] + box[2] / 2, cy = off[1] + box[1] + box[3] / 2;
  await page.mouse.move(cx, cy);
  // (no click: with the automatic camera a click on a unit follows it)
  const want = drive === 'follow' ? 'follow' : 'free';
  for (let i = 0; i < 4; i++) {
    const m = await fr.evaluate('window.acweb && acweb.cam ? acweb.cam.mode : null');
    if (m === want) break;
    await page.keyboard.press(m === 'auto' ? (want === 'follow' ? 'KeyN' : 'Tab') : 'Tab');
    driveLog.push([Date.now(), 'key for ' + want + ' (was ' + m + ')']);
    await sleep(500);
  }
  driving = true;
  const moves = ['KeyW', 'KeyW', 'KeyD', 'KeyW', 'KeyA', 'KeyE', 'KeyW', 'KeyS', 'KeyQ', 'KeyW'];
  let k = 0, seed = 12345;
  const rnd = () => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed / 0x7fffffff; };
  while (!done && Date.now() - started < SECS * 1000 - 1500) {
    const key = moves[k++ % moves.length];
    await page.keyboard.down(key);
    if (k % 3 === 0) await page.keyboard.down('ShiftRight').catch(() => {});
    // a drag: the mouse pressed, moved along a curve for 0.6-2.2 s, released
    let x = cx + (rnd() - 0.5) * box[2] * 0.5, y = cy + (rnd() - 0.5) * box[3] * 0.4;
    await page.mouse.move(x, y);
    await page.mouse.down();
    const len = 600 + rnd() * 1600, t0 = Date.now(), vx = (rnd() - 0.5) * (far ? 60 : 14), vy = (rnd() - 0.5) * (far ? 24 : 6);
    while (Date.now() - t0 < len && !done) {
      x = Math.min(off[0] + box[0] + box[2] - 4, Math.max(off[0] + box[0] + 4, x + vx + (rnd() - 0.5) * 3));
      y = Math.min(off[1] + box[1] + box[3] - 4, Math.max(off[1] + box[1] + 4, y + vy + (rnd() - 0.5) * 2));
      await page.mouse.move(x, y);
      await sleep(far ? 4 : 8);
    }
    await page.mouse.up();
    if (k % 3 === 0) await page.keyboard.up('ShiftRight').catch(() => {});
    await page.keyboard.up(key);
    if (drive !== 'follow' && k % 7 === 0) { await page.keyboard.press('KeyF'); driveLog.push([Date.now(), 'F']); }
    if (drive === 'follow' && k % 5 === 0) { await page.keyboard.press('KeyN'); driveLog.push([Date.now(), 'N']); }
    await sleep(100 + rnd() * 300);
  }
  driving = false;
}
const drv = drive !== 'none' ? driver().catch((e) => { console.error('flicker: driver: ' + e.message); }) : null;
while (Date.now() - started < SECS * 1000) { await sleep(1000); await drain(); }
done = false;
await drain();
const last = await info();
if (rec) { rec.kill('SIGINT'); await sleep(1500); }
done = true;
if (drv) await Promise.race([drv, sleep(4000)]);
done = false;
await finish();

// ---- the report -----------------------------------------------------------------------------------------------
const rep = { url: url, browser: browserName + ' ' + browser.version(), headed: headed, res: W + 'x' + H, secs: SECS, drive: drive, thr: THR, run: RUN,
              renderer: first && first.renderer, first: first, last: last, summary: [], flashes: {}, camera: {}, resizes: {}, rungs: {} };
let total = 0, n = 0;
for (const [key, st] of streams) {
  if (!st.frames.length) continue;
  n++;
  for (const d of driveLog) st.events.push([d[0], 'driver: ' + d[1]]);
  st.events.sort((a, b) => a[0] - b[0]);
  const flashes = detect(st.frames, st.events);
  const name = streams.size > 1 ? 'frame ' + n + ' ' + key.slice(0, 60) : 'page';
  rep.summary.push(summary(name, st.frames, flashes));
  rep.flashes[name] = flashes;
  rep.camera[name] = poseGlitches(st.frames, flashes);
  rep.summary[rep.summary.length - 1].cameraOnly = rep.camera[name].length;
  total += rep.camera[name].length;
  rep.resizes[name] = st.events.filter((e) => /^canvas /.test(e[1])).map((e) => [Math.round((e[0] - st.frames[0].t) / 100) / 10, e[1]]);
  rep.rungs[name] = st.events.filter((e) => /^rung /.test(e[1])).map((e) => [Math.round((e[0] - st.frames[0].t) / 100) / 10, e[1]]);
  total += flashes.filter((f) => f.counted).length;
  fs.writeFileSync(path.join(out, 'samples-' + n + '.json'), JSON.stringify({ href: st.href, frames: st.frames.map((f) => [f.t, Buffer.from(f.g).toString('hex'), f.w, f.h, f.cam, f.mode, f.own, f.gt, f.rung, f.look]), events: st.events }));
}
if (recFile && fs.existsSync(recFile)) {
  const frames = videoFrames(recFile);
  const flashes = detect(frames, null);
  rep.summary.push(summary('screen recording', frames, flashes));
  rep.flashes['screen recording'] = flashes;
  total += flashes.length;   // (a recording has no camera numbers: every one counts)
}
rep.total = total;
fs.writeFileSync(path.join(out, 'flicker.json'), JSON.stringify(rep, null, 1));
for (const s of rep.summary) console.log('flicker: ' + JSON.stringify(s));
for (const [name, fl] of Object.entries(rep.flashes)) for (const f of fl) {
  console.log('  ' + (f.counted ? 'flash' : 'not counted') + ' [' + name + '] at ' + f.s + ' s' + (f.gameTime !== undefined ? ' (game ' + f.gameTime + ')' : '') + ': ' + f.kind + ', ' + f.frames + ' frame(s), diff ' + f.diff + ', back ' + f.back
    + ', brightness ' + f.brightness.join(' > ') + (f.cameraMode ? ', camera ' + f.cameraMode : '') + (f.cameraJump ? ', eye ' + f.cameraJump.eyeM + ' m / turn ' + f.cameraJump.turnDeg + ' deg (after: ' + f.cameraJump.backEyeM + ' m / ' + f.cameraJump.backTurnDeg + ')' : '')
    + (f.mouseLook ? ', mouse ' + JSON.stringify(f.mouseLook) : '') + (f.near && f.near.length ? ' | ' + f.near.map((e) => e[0] + ' ms: ' + e[1]).join(' ; ').slice(0, 300) : ''));
}
for (const [name, gl] of Object.entries(rep.camera)) for (const g of gl) console.log('  camera [' + name + '] at ' + g.s + ' s (game ' + g.gameTime + '), ' + g.cameraMode + ': ' + g.why + ', picture diff ' + g.pictureDiff);
console.log('flicker: ' + total + ' flash(es) in ' + rep.summary.map((s) => s.frames).reduce((a, b) => a + b, 0) + ' frames' + (total > ALLOW ? ' : FAIL' : ' : ok'));
process.exit(total > ALLOW ? 1 : 0);
