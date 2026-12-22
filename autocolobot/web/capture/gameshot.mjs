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
    for (let i = 0; i < ats.length; i++) {
      await sleep(Math.max(0, ats[i] * 1000 - (Date.now() - t0)));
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
