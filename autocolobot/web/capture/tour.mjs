#!/usr/bin/env node
// The planet tour: every level of the full game's page (mode play) started with ?scene=<level> in headless Chrome
// with the GPU, in a desktop window and in a phone-size window, three fixed views each, the frame rate and the
// console's errors. For before/after pictures of the renderer per planet (tour-sheet.py makes the contact sheets).
//
//   node tour.mjs --site <built play dir> --out <dir> --playwright <dir with node_modules/playwright-core>
//        [--scenes missions101,exercises305,...] [--levels <data/levels dir>] [--groups missions1,exercises3,...]
//        [--query 'look=0&post=0'] [--at 8] [--windows desktop,phone] [--res 1920x1080] [--mobile 915x412@2.625]
//        [--timeout 180]
//
//   --levels   the game's levels directory: every level under missions, freemissions, exercises, challenges and
//              battles is toured (--groups narrows it: <category><chapter>, e.g. missions6 = Volcano's missions)
//   --at       seconds after the level has loaded at which the first picture is taken (default 8)
// Views (the same for a level in every run: they are worked out from the level's ground and its first objects):
//   base   the game's own view at --at seconds, with the interface (what a player sees first)
//   far    pinned: from 80 m behind and 26 m over the base, looking across it at the land beyond
//   sky    pinned: from the ground 35 m beside the base, looking 24 degrees up along the same line
// "The base" is the spaceship if the level has one, else the astronaut, else what the game's camera looks at; the
// line runs from there to the middle of the map (to +x when the base is in the middle).
// Out: <out>/<window>/<scene>-{base,far,sky}.png, <out>/tour.json (per scene and window: look, rung, size, fps over
// 3 s of the base view, frames over 33 ms, errors, the views), one line per scene on stdout.
import { createRequire } from 'node:module';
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
if (!args.site || !args.out || !args.playwright || (!args.scenes && !args.levels)) {
  console.error('usage: tour.mjs --site <dir> --out <dir> --playwright <dir> (--scenes a,b | --levels <dir>) [options]'); process.exit(2);
}
const CATS = ['missions', 'freemissions', 'exercises', 'challenges', 'battles'];
let scenes = [];
if (args.scenes) scenes = args.scenes.split(',');
else {
  const groups = args.groups ? args.groups.split(',') : null;
  for (const cat of CATS) {
    const dir = path.join(args.levels, cat);
    if (!fs.existsSync(dir)) continue;
    for (const ch of fs.readdirSync(dir).filter((n) => /^chapter\d{3}$/.test(n)).sort()) {
      const c = Number(ch.slice(7));
      if (groups && !groups.includes(cat + c)) continue;
      for (const lv of fs.readdirSync(path.join(dir, ch)).filter((n) => /^level\d{3}$/.test(n)).sort())
        if (fs.existsSync(path.join(dir, ch, lv, 'scene.txt'))) scenes.push(cat + c + String(Number(lv.slice(5))).padStart(2, '0'));
    }
  }
}
const at = Number(args.at || 8);
const windows = (args.windows || 'desktop,phone').split(',');
const [resW, resH] = (args.res || '1920x1080').split('x').map(Number);
const mobile = /^(\d+)x(\d+)@([\d.]+)$/.exec(args.mobile || '915x412@2.625');
const out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });

function findChrome() {
  if (args.chrome) return args.chrome;
  const base = path.join(os.homedir(), '.cache/puppeteer/chrome');
  const vers = fs.existsSync(base) ? fs.readdirSync(base).sort() : [];
  for (const v of vers.reverse()) {
    const p = path.join(base, v, 'chrome-linux64/chrome');
    if (fs.existsSync(p)) return p;
  }
  throw new Error('no Chrome found: pass --chrome <binary>');
}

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
const base = 'http://127.0.0.1:' + server.address().port + '/';

const require = createRequire(path.join(path.resolve(args.playwright), 'x.js'));
const pw = require('playwright-core');
const browser = await pw.chromium.launch({
  executablePath: findChrome(), headless: true,
  args: ['--no-sandbox', '--headless=new', '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=gl-egl', '--use-gl=angle', '--mute-audio',
         '--disable-background-timer-throttling', '--disable-renderer-backgrounding'],
});
const CTX = {
  desktop: { viewport: { width: resW, height: resH + 60 }, deviceScaleFactor: 1 },
  phone: { viewport: { width: Number(mobile[1]), height: Number(mobile[2]) }, deviceScaleFactor: Number(mobile[3]), isMobile: true, hasTouch: true,
           userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36' },
};
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
// The level's fixed views (page side). Types: 3 = the spaceship, 300 = the astronaut (object_type.h).
const VIEWS = `(function () {
  const g = Module._acweb_ground, half = Module._acweb_bounds();
  Module._acweb_objects(); Module._acweb_camera_get();
  const objs = Module.acwebObjects || [], cam = Module.acwebCam || [0, 0, 0, 0, 0, 0];
  const o = objs.find(function (q) { return q.type === 3; }) || objs.find(function (q) { return q.type === 300; });
  const b = o ? [o.x, o.z] : [cam[3], cam[5]], what = o ? (o.type === 3 ? 'ship' : 'astronaut') : 'camera';
  let dx = -b[0], dz = -b[1]; const l = Math.hypot(dx, dz);
  if (l < 40) { dx = 1; dz = 0; } else { dx /= l; dz /= l; }
  const gb = g(b[0], b[1]);
  const ex = b[0] - dx * 80, ez = b[1] - dz * 80;
  let top = gb; for (let d = 0; d <= 80; d += 5) top = Math.max(top, g(b[0] - dx * d, b[1] - dz * d));
  const sx = b[0] - dx * 10 - dz * 35, sz = b[1] - dz * 10 + dx * 35, sy = g(sx, sz) + 4;
  return { base: what, at: [b[0], gb, b[1]], dir: [dx, dz], half: half, objects: objs.length,
    far: { eye: [ex, top + 26, ez], look: [b[0] + dx * 60, gb + 2, b[1] + dz * 60] },
    sky: { eye: [sx, sy, sz], look: [sx + dx * 100, sy + 45, sz + dz * 100] } };
})()`;
const FPS = `new Promise(function (done) {
  const t = []; function f(now) { t.push(now); if (now - t[0] < 3000) requestAnimationFrame(f); else {
    const d = []; for (let i = 1; i < t.length; i++) d.push(t[i] - t[i - 1]); d.sort(function (a, b) { return a - b; });
    done({ fps: Math.round(10000 * d.length / (t[t.length - 1] - t[0])) / 10, median: Math.round(d[d.length >> 1] * 10) / 10,
           p95: Math.round(d[Math.floor(d.length * 0.95)] * 10) / 10, over33: d.filter(function (x) { return x > 33.4; }).length, frames: d.length }); } }
  requestAnimationFrame(f); })`;
const pin = (v) => 'Module._acweb_camera(1, ' + v.eye.concat(v.look).join(', ') + ')';
const file = path.join(out, 'tour.json');
const results = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : {};
let failed = 0;
for (const scene of scenes) {
  results[scene] = results[scene] || {};
  for (const win of windows) {
    fs.mkdirSync(path.join(out, win), { recursive: true });
    const ctx = await browser.newContext(CTX[win]);
    const page = await ctx.newPage();
    const errors = [], log = [];
    page.on('console', (m) => { const t = m.text(); log.push(t); if (/\[ERROR\]|exception|GL_INVALID|WebGL: /i.test(t)) errors.push(t.slice(0, 200)); });
    page.on('pageerror', (e) => errors.push('pageerror: ' + String(e).slice(0, 300)));
    let r = {};
    try {
      await page.goto(base + '?scene=' + scene + (args.query ? '&' + args.query : ''));
      await page.waitForFunction('window.acweb && acweb.levelLoaded && !document.getElementById("loading").classList.contains("shown")', null,
        { timeout: Number(args.timeout || 180) * 1000 });
      // a challenge opens with its instructions over the picture (the SatCom): switched off by its own button
      await sleep(2000);
      const off = await page.evaluate(`(function () { const l = Module.ccall('acweb_ui_dump', 'string', [], []).split('\\n').map(function (x) { return x.split('\\t'); })
        .find(function (f) { return /^SatCom on standby/.test(f[7] || '') && +f[4] > 0; }); return l ? [+l[2] + l[4] / 2, +l[3] + l[5] / 2] : null; })()`);
      if (off) {
        const box = await page.locator('#canvas').boundingBox();
        if (win === 'phone') await page.touchscreen.tap(box.x + off[0] * box.width, box.y + off[1] * box.height);
        else { await page.mouse.click(box.x + off[0] * box.width, box.y + off[1] * box.height); await page.mouse.move(box.x + box.width * 0.5, box.y + 4); }
        r.satcom = 'closed';
      }
      await sleep(at * 1000 - 2000);
      r.fps = await page.evaluate(FPS);
      await page.screenshot({ path: path.join(out, win, scene + '-base.png') });
      r.views = await page.evaluate(VIEWS);
      for (const v of ['far', 'sky']) {
        await page.evaluate(pin(r.views[v]));
        await sleep(900);
        await page.screenshot({ path: path.join(out, win, scene + '-' + v + '.png') });
      }
      Object.assign(r, await page.evaluate(`(function () { const a = window.acweb; return { state: a.state, look: a.look, post: a.post, rung: a.rung,
        preset: a.preset, size: a.size, steps: (a.autoQuality || []).length, playing: Module._acweb_playing() }; })()`));
    } catch (e) {
      failed++;
      r.error = String(e).slice(0, 300);
      try { await page.screenshot({ path: path.join(out, win, scene + '-error.png') }); } catch (e2) { /* no page */ }
    }
    const other = [...new Set(errors)].filter((t) => !/shadow\d+\.png/.test(t));
    r.errors = errors.length; r.otherErrors = other.slice(0, 8);
    results[scene][win] = r;
    fs.writeFileSync(path.join(out, win, scene + '.log'), log.join('\n'));
    await ctx.close();
    console.log('tour: ' + scene + ' ' + win + ' ' + (r.error ? 'ERROR ' + r.error : 'look ' + r.look + ' rung ' + r.rung + ' fps ' + r.fps.fps + ' over33 ' + r.fps.over33 +
      ' base ' + r.views.base + ' errors ' + r.errors + (other.length ? ' OTHER ' + JSON.stringify(other).slice(0, 300) : '')));
  }
  fs.writeFileSync(file, JSON.stringify(results, null, 1));
}
await browser.close();
server.close();
process.exit(failed ? 1 : 0);
