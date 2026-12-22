#!/usr/bin/env node
// Screenshots of the full game's page (mode play) in headless Chrome with the GPU: the menus, or levels started
// with ?scene=<level> (the engine's --runscene), each after a fixed wait. For before/after pictures per planet;
// a level's start is still (nothing moves until the player acts), so two runs show the same view.
//
//   node gameshot.mjs --site <built play dir> --out <dir> --playwright <dir with node_modules/playwright-core>
//        [--scenes missions101,missions201,...|menu] [--query 'look=2&post=2'] [--at 6,14] [--res 1920x1080]
//        [--mobile 915x412@2.625] [--tag name] [--keys 'F1,Escape'] [--eval file.js] [--timeout 180]
//
//   --at      seconds after the level has loaded at which a picture is taken (default 8)
//   --mobile  a phone: viewport in CSS pixels at that devicePixelRatio, touch, a phone's user agent
//   --keys    keys pressed (one per --at time, in order) after each picture: to walk through panels
//   --clicks  clicks made after each picture, one per --at time: x:y in fractions of the canvas (0.5:0.33), "-" = none
//   --eval    a script evaluated in the page after the level has loaded (async function body; `page` is not there)
//   --water   put the camera on the level's water (lava on Volcano and Crystalium): N views (default 2), each from
//             the shore over the largest stretches of it, pinned (acweb_camera). Pictures <scene>-water<k>-<at>.png;
//             shots.json gets the level of the water and the views. A level without water in reach: one line, no picture.
//   --cam     one pinned view instead: ex,ey,ez,lx,ly,lz in metres (eye, look-at; y is up)
// Out: <out>/<tag->scene-<at>.png, <out>/<tag->shots.json (acweb per scene: look, rung, size, fps reading, errors)
import { createRequire } from 'node:module';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const a = process.argv[i];
  if (!a.startsWith('--')) { console.error('unexpected argument ' + a); process.exit(2); }
  if (a === '--water' && !/^\d+$/.test(process.argv[i + 1] || '')) { args.water = '2'; continue; }
  args[a.slice(2)] = process.argv[++i];
}
if (!args.site || !args.out || !args.playwright) { console.error('usage: gameshot.mjs --site <dir> --out <dir> --playwright <dir> [options]'); process.exit(2); }
const scenes = (args.scenes || 'menu').split(',');
const ats = (args.at || '8').split(',').map(Number);
const keys = args.keys ? args.keys.split(',') : [];
const clicks = args.clicks ? args.clicks.split(',') : [];
const [resW, resH] = (args.res || '1920x1080').split('x').map(Number);
const mobile = args.mobile ? /^(\d+)x(\d+)@([\d.]+)$/.exec(args.mobile) : null;
const tag = args.tag ? args.tag + '-' : '';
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
const ctxOpts = mobile
  ? { viewport: { width: Number(mobile[1]), height: Number(mobile[2]) }, deviceScaleFactor: Number(mobile[3]), isMobile: true, hasTouch: true,
      userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36' }
  : { viewport: { width: resW, height: resH + 60 }, deviceScaleFactor: 1 };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
// --water: where the level's water is. acweb_ground(x, z) is the higher of the ground and the water, so over water
// it reads one value, the lowest on the map, at many points. Views: a point of open water (as far from land as it
// gets, one per region of the map), looked at from the nearest land, the eye 6 m over the ground and 30 m back.
const WATER_VIEWS = `(function (want) {
  const g = Module._acweb_ground, half = Module._acweb_bounds() - 8, step = Math.max(4, half / 60), pts = [];
  let lo = Infinity;
  for (let x = -half; x <= half; x += step) for (let z = -half; z <= half; z += step) { const h = g(x, z); pts.push([x, z, h]); if (h < lo) lo = h; }
  const wet = pts.filter(function (p) { return p[2] < lo + 0.02; }), dry = pts.filter(function (p) { return p[2] > lo + 0.5; });
  if (wet.length < 12 || !dry.length) return { level: lo, wet: wet.length, of: pts.length, views: [] };
  const near = function (p, list) { let b = null, bd = Infinity; for (const q of list) { const d = Math.hypot(q[0] - p[0], q[1] - p[1]); if (d < bd) { bd = d; b = q; } } return [b, bd]; };
  // open water within reach of land: 12 to 45 m from the shore, the farther the better
  const cand = wet.map(function (p) { const n = near(p, dry); return { p: p, land: n[0], d: n[1] }; }).filter(function (c) { return c.d >= 12 && c.d <= 45; })
    .sort(function (a, b) { return b.d - a.d; });
  const views = [];
  for (const c of cand) {
    if (views.length >= want) break;
    if (views.some(function (v) { return Math.hypot(v.look[0] - c.p[0], v.look[2] - c.p[1]) < half / 3; })) continue;
    const dx = c.land[0] - c.p[0], dz = c.land[1] - c.p[1], l = Math.hypot(dx, dz) || 1;
    const ex = c.p[0] + dx / l * (c.d + 18), ez = c.p[1] + dz / l * (c.d + 18);
    views.push({ eye: [ex, Math.max(g(ex, ez), c.land[2]) + 6, ez], look: [c.p[0], lo, c.p[1]], shore: Math.round(c.d) });
  }
  return { level: lo, wet: wet.length, of: pts.length, views: views };
})`;
const pinCam = (v) => 'Module._acweb_camera(1, ' + v.eye.concat(v.look).join(', ') + ')';
const results = {};
let failed = 0;
for (const scene of scenes) {
  const ctx = await browser.newContext(ctxOpts);
  const page = await ctx.newPage();
  const errors = [], log = [];
  page.on('console', (m) => { const t = m.text(); log.push(t); if (/\[ERROR\]|exception|GL_INVALID|WebGL: /i.test(t)) errors.push(t.slice(0, 200)); });
  page.on('pageerror', (e) => errors.push('pageerror: ' + String(e).slice(0, 300)));
  const q = (scene === 'menu' ? '' : 'scene=' + scene + '&') + (args.query || '');
  try {
    await page.goto(base + '?' + q);
    const tmo = Number(args.timeout || 180) * 1000;
    if (scene === 'menu') await page.waitForFunction('window.acweb && acweb.state === "running" && !document.getElementById("loading").classList.contains("shown")', null, { timeout: tmo });
    else await page.waitForFunction('window.acweb && acweb.levelLoaded && !document.getElementById("loading").classList.contains("shown")', null, { timeout: tmo });
    if (args.eval) await page.evaluate('(async function () {' + fs.readFileSync(args.eval, 'utf8') + '})()');
    const t0 = Date.now();
    let water = null, views = [];
    if (args.water && scene !== 'menu') {
      water = await page.evaluate(WATER_VIEWS + '(' + Number(args.water) + ')');
      views = water.views;
      if (!views.length) console.log('gameshot: ' + scene + ': no water in reach of land (lowest ' + water.level.toFixed(1) + ' m at ' + water.wet + ' of ' + water.of + ' points)');
    }
    if (args.cam) views = [{ eye: args.cam.split(',').map(Number).slice(0, 3), look: args.cam.split(',').map(Number).slice(3, 6) }];
    for (let i = 0; i < ats.length; i++) {
      await sleep(Math.max(0, ats[i] * 1000 - (Date.now() - t0)));
      for (let k = 0; k < views.length; k++) {
        await page.evaluate(pinCam(views[k]));
        await sleep(700);
        await page.screenshot({ path: path.join(out, tag + scene + (args.cam ? '-cam-' : '-water' + (k + 1) + '-') + ats[i] + '.png') });
      }
      if (views.length) continue;
      await page.screenshot({ path: path.join(out, tag + scene + '-' + ats[i] + '.png') });
      if (keys[i] && keys[i] !== '-') await page.keyboard.press(keys[i]);
      if (clicks[i] && clicks[i] !== '-') {
        const [fx, fy] = clicks[i].split(':').map(Number);
        const box = await page.locator('#canvas').boundingBox();
        if (mobile) await page.touchscreen.tap(box.x + fx * box.width, box.y + fy * box.height);
        else await page.mouse.click(box.x + fx * box.width, box.y + fy * box.height);
      }
    }
    results[scene] = await page.evaluate(`(function () { const a = window.acweb; return { state: a.state, look: a.look, post: a.post, rung: a.rung, preset: a.preset, size: a.size,
      auto: a.auto, levelLoads: a.levelLoads, autoQuality: a.autoQuality, stats: (document.getElementById('stats') || {}).textContent || '' }; })()`);
    if (water) results[scene].water = water;
  } catch (e) {
    failed++;
    results[scene] = { error: String(e).slice(0, 300) };
    try { await page.screenshot({ path: path.join(out, tag + scene + '-error.png') }); } catch (e2) { /* no page */ }
  }
  results[scene].errors = errors.length;
  results[scene].errorLines = [...new Set(errors)].slice(0, 12);
  fs.writeFileSync(path.join(out, tag + scene + '.log'), log.join('\n'));
  console.log('gameshot: ' + scene + ' ' + JSON.stringify(results[scene]).slice(0, 600));
  await ctx.close();
}
fs.writeFileSync(path.join(out, tag + 'shots.json'), JSON.stringify(results, null, 1));
await browser.close();
server.close();
process.exit(failed ? 1 : 0);
