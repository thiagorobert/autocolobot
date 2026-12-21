#!/usr/bin/env node
// The duel page in a phone-sized window of Firefox or WebKit (playwright-core; capture.mjs covers Chrome): does it
// start, which preset and rung does it pick, what frame rate, any page error. A check of the page, not a benchmark.
//
//   node phonetest.mjs --site <built duel dir> --out <dir> --playwright <dir with node_modules/playwright-core>
//        [--browsers <PLAYWRIGHT_BROWSERS_PATH>] [--browser firefox|webkit] [--viewport 412x915] [--dpr 2.625]
//        [--query 'stats=1'] [--seconds 40] [--seed 1001]
// Out: <out>/page.png, <out>/phonetest.json (renderer, preset, rung, the automatic steps, fps readings, errors).
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { createRequire } from 'node:module';

const args = {};
for (let i = 2; i < process.argv.length; i += 2) args[process.argv[i].slice(2)] = process.argv[i + 1];
if (!args.site || !args.out || !args.playwright) { console.error('usage: phonetest.mjs --site <dir> --out <dir> --playwright <dir> [options]'); process.exit(2); }
const out = path.resolve(args.out);
fs.mkdirSync(out, { recursive: true });
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };
const server = http.createServer((req, res) => {
  let rel = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  if (rel.endsWith('/')) rel += 'index.html';
  const file = path.join(path.resolve(args.site), path.normalize(rel));
  if (!file.startsWith(path.resolve(args.site))) { res.writeHead(403).end(); return; }
  fs.readFile(file, (err, buf) => {
    if (err) { res.writeHead(404).end(); return; }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(buf);
  });
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const require = createRequire(path.join(path.resolve(args.playwright), 'x.js'));
if (args.browsers) process.env.PLAYWRIGHT_BROWSERS_PATH = path.resolve(args.browsers);
const pw = require('playwright-core');
const name = args.browser || 'firefox';
const [vw, vh] = (args.viewport || '412x915').split('x').map(Number);
const browser = name === 'webkit' ? await pw.webkit.launch({ headless: true })
  : await pw.firefox.launch({ headless: true, firefoxUserPrefs: { 'webgl.force-enabled': true, 'layers.acceleration.force-enabled': true } });
const ua = name === 'webkit'
  ? 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_5 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.5 Mobile/15E148 Safari/604.1'
  : 'Mozilla/5.0 (Android 14; Mobile; rv:133.0) Gecko/133.0 Firefox/133.0';
const ctx = await browser.newContext({ viewport: { width: vw, height: vh }, deviceScaleFactor: Number(args.dpr || 2.625), hasTouch: true, userAgent: ua,
                                       ...(name === 'webkit' ? { isMobile: true } : {}) });
const page = await ctx.newPage();
const errors = [], log = fs.createWriteStream(path.join(out, 'console.log'));
page.on('pageerror', (e) => errors.push(String(e).slice(0, 300)));
page.on('console', (m) => log.write(m.text() + '\n'));
const url = 'http://127.0.0.1:' + server.address().port + '/?seed=' + (args.seed || 1001) + (args.query ? '&' + args.query : '');
console.log('phonetest: ' + name + ' ' + browser.version() + ' ' + url);
const t0 = Date.now();
await page.goto(url);
let state = 'timeout';
for (let i = 0; i < 1200; i++) {
  state = await page.evaluate('window.acweb ? (acweb.state === "aborted" ? "aborted" : acweb.levelLoaded ? "loaded" : "") : ""');
  if (state) break;
  await page.waitForTimeout(100);
}
const loadS = (Date.now() - t0) / 1000;
let fps = [];
if (state === 'loaded') {
  // the page's own frame clock, one reading per second
  await page.evaluate(`window.__fps = []; (function () { let last = performance.now(), n = 0, t = last;
    (function f(now) { n++; if (now - t >= 1000) { window.__fps.push(Math.round(n * 10000 / (now - t)) / 10); n = 0; t = now; } requestAnimationFrame(f); })(last); })()`);
  await page.waitForTimeout(Number(args.seconds || 40) * 1000);
  fps = await page.evaluate('window.__fps');
}
await page.screenshot({ path: path.join(out, 'page.png') });
const info = await page.evaluate(`JSON.stringify(window.acweb ? { state: acweb.state, renderer: acweb.renderer, quality: acweb.quality, preset: acweb.preset, phone: acweb.phone,
  rung: acweb.rung, auto: acweb.auto, size: acweb.size, scale: acweb.scale, look: acweb.look, post: acweb.post, autoQuality: acweb.autoQuality, rtf: acweb.rtf, warmMs: acweb.warmMs,
  loadingText: document.querySelector('#loading .msg').textContent + ' / ' + document.querySelector('#loading .sub').textContent } : null)`);
const sorted = fps.slice().sort((a, b) => a - b);
const res = { browser: name + ' ' + browser.version(), url, viewport: vw + 'x' + vh, state, loadSeconds: loadS, fpsMedian: sorted[Math.floor(sorted.length / 2)] ?? null,
              fpsMin: sorted[0] ?? null, fps, errors, page: JSON.parse(info) };
fs.writeFileSync(path.join(out, 'phonetest.json'), JSON.stringify(res, null, 1));
console.log('phonetest: ' + state + ' after ' + loadS.toFixed(1) + ' s; ' + (res.page ? res.page.renderer + '; preset ' + res.page.preset + ', rung ' + res.page.rung + ', ' + res.page.size : '')
  + '; fps median ' + res.fpsMedian + ', min ' + res.fpsMin + '; ' + errors.length + ' page errors' + (res.page && res.page.autoQuality.length ? '; steps: ' + res.page.autoQuality.map((q) => q.step).join('; ') : ''));
log.end();
await browser.close();
server.close();
process.exit(0);
