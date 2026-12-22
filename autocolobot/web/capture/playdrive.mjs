#!/usr/bin/env node
// Drives the full game's page (mode play) in headless Chrome with the GPU, as a phone or a desktop: a scenario
// script taps, drags, pinches, types and takes pictures. For the touch, typing and interface-scale checks.
//
//   node playdrive.mjs --site <built play dir> --out <dir> --playwright <dir with node_modules/playwright-core>
//        --script <scenario.mjs> [--scene missions101] [--query 'pad=1'] [--mobile 915x412@2.625] [--res 1280x720]
//        [--timeout 180]
//
// The scenario's default export is `async function (h)`; h has:
//   page, cdp           Playwright's page and a CDP session on it
//   shot(name)          <out>/<name>.png (the whole page)
//   box()               the canvas's box in CSS pixels
//   tap(fx, fy)         a finger's tap (a mouse click without --mobile) at a fraction of the canvas, y from the top
//   drag(fx0, fy0, fx1, fy1, ms)       one finger (without --mobile: the left button) from a to b
//   pinch(fx, fy, d0, d1, ms)          two fingers round a point, from d0 to d1 CSS pixels apart
//   touch(type, points) a raw touch event (Input.dispatchTouchEvent): points [{x, y, id}] in CSS pixels
//   type(text)          typed as a keyboard does (Input.insertText is what a phone's keyboard does: see ime())
//   ime(text)           text committed as a phone's keyboard commits it (no key events, an input event)
//   key(name)           a key press (Playwright's names)
//   ev(js)              evaluates in the page
//   sleep(ms), log(...)
// Out: the pictures, <out>/console.log, <out>/result.json (what the scenario returned, the errors seen).
import { createRequire } from 'node:module';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

const args = {};
for (let i = 2; i < process.argv.length; i++) {
  const a = process.argv[i];
  if (!a.startsWith('--')) { console.error('unexpected argument ' + a); process.exit(2); }
  args[a.slice(2)] = process.argv[++i];
}
if (!args.site || !args.out || !args.playwright || !args.script) { console.error('usage: playdrive.mjs --site <dir> --out <dir> --playwright <dir> --script <file> [options]'); process.exit(2); }
const [resW, resH] = (args.res || '1280x720').split('x').map(Number);
const mobile = args.mobile ? /^(\d+)x(\d+)@([\d.]+)$/.exec(args.mobile) : null;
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
const ctx = await browser.newContext(mobile
  ? { viewport: { width: Number(mobile[1]), height: Number(mobile[2]) }, deviceScaleFactor: Number(mobile[3]), isMobile: true, hasTouch: true,
      userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36' }
  : { viewport: { width: resW, height: resH }, deviceScaleFactor: 1 });
const page = await ctx.newPage();
const cdp = await ctx.newCDPSession(page);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const errors = [], log = [];
page.on('console', (m) => { const t = m.text(); log.push(t); if (/\[ERROR\]|exception|GL_INVALID|WebGL: /i.test(t)) errors.push(t.slice(0, 200)); });
page.on('pageerror', (e) => errors.push('pageerror: ' + String(e).slice(0, 300)));

const box = () => page.locator('#canvas').boundingBox();
const at = async (fx, fy) => { const b = await box(); return { x: b.x + fx * b.width, y: b.y + fy * b.height }; };
const touch = (type, points) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: points.map((p) => ({ x: p.x, y: p.y, id: p.id || 0, radiusX: 8, radiusY: 8, force: 1 })) });
const h = {
  page, cdp, sleep, box, touch,
  log: (...a) => console.log('playdrive:', ...a),
  shot: (name) => process.env.NOSHOT && !name.startsWith('13') ? null : page.screenshot({ path: path.join(out, name + '.png') }),
  ev: (js) => page.evaluate(js),
  key: (name) => page.keyboard.press(name),
  type: (text) => page.keyboard.type(text, { delay: 30 }),
  ime: (text) => cdp.send('Input.insertText', { text }),
  async tap(fx, fy) {
    const p = await at(fx, fy);
    if (!mobile) { await page.mouse.click(p.x, p.y); return; }
    await touch('touchStart', [p]); await sleep(60); await touch('touchEnd', []);
  },
  async drag(fx0, fy0, fx1, fy1, ms = 400) {
    const a = await at(fx0, fy0), b = await at(fx1, fy1), n = Math.max(4, Math.round(ms / 16));
    if (mobile) await touch('touchStart', [a]); else { await page.mouse.move(a.x, a.y); await page.mouse.down(); }
    for (let i = 1; i <= n; i++) {
      const p = { x: a.x + (b.x - a.x) * i / n, y: a.y + (b.y - a.y) * i / n };
      if (mobile) await touch('touchMove', [p]); else await page.mouse.move(p.x, p.y);
      await sleep(ms / n);
    }
    if (mobile) await touch('touchEnd', []); else await page.mouse.up();
  },
  async pinch(fx, fy, d0, d1, ms = 400) {
    const c = await at(fx, fy), n = Math.max(4, Math.round(ms / 16));
    const two = (d) => [{ x: c.x - d / 2, y: c.y, id: 0 }, { x: c.x + d / 2, y: c.y, id: 1 }];
    await touch('touchStart', two(d0));
    for (let i = 1; i <= n; i++) { await touch('touchMove', two(d0 + (d1 - d0) * i / n)); await sleep(ms / n); }
    await touch('touchEnd', []);
  },
};

let result = null, failed = 0;
try {
  const q = (args.scene ? 'scene=' + args.scene + '&' : '') + (args.query || '');
  await page.goto(base + '?' + q);
  const tmo = Number(args.timeout || 180) * 1000;
  await page.waitForFunction(args.scene
    ? 'window.acweb && acweb.levelLoaded && !document.getElementById("loading").classList.contains("shown")'
    : 'window.acweb && acweb.state === "running" && !document.getElementById("loading").classList.contains("shown")', null, { timeout: tmo });
  const scenario = (await import(pathToFileURL(path.resolve(args.script)).href)).default;
  result = await scenario(h);
} catch (e) {
  failed = 1;
  result = { error: String(e && e.stack || e).slice(0, 600) };
  try { await page.screenshot({ path: path.join(out, 'error.png') }); } catch (e2) { /* no page */ }
}
fs.writeFileSync(path.join(out, 'console.log'), log.join('\n'));
fs.writeFileSync(path.join(out, 'result.json'), JSON.stringify({ result, errors: [...new Set(errors)].slice(0, 20) }, null, 1));
console.log('playdrive: ' + JSON.stringify({ result, errors: errors.length }).slice(0, 900));
await browser.close();
server.close();
process.exit(failed);
