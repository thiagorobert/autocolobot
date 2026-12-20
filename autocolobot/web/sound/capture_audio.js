#!/usr/bin/env node
/*
 * Record what a built page plays, in headless Chrome: serve SITE, open the page, switch the sound on
 * (a real click on "Click for sound" by default: the browsers' gesture rule is part of the test), record
 * the mixer's output (acsound.js startCapture: the PCM that goes to the speakers) for a window of real
 * time, and write a 16-bit WAV plus the mixer's counters.
 *
 *   PUPPETEER=<.../puppeteer-core/lib/puppeteer/puppeteer-core.js> CHROME=<chrome binary> \
 *     node capture_audio.js --site DIR --out FILE.wav [--query 'seed=7&speed=1'] [--start 20] [--seconds 30]
 *                           [--gesture click|none|policy] [--size 1280x720] [--shot FILE.png]
 *
 * --start: real seconds after the level loaded before recording; --gesture none: no click and no autoplay
 * flag (the sound must stay off: the test of the rule); policy: Chrome's no-user-gesture flag instead of a click.
 * Prints one JSON line: {renderer, sound: <acweb.sound>, seconds, peak, rms, wav}.
 */
'use strict';
const fs = require('fs');
const http = require('http');
const path = require('path');

const args = {};
for (let i = 2; i < process.argv.length; i += 2) args[process.argv[i].replace(/^--/, '')] = process.argv[i + 1];
const site = path.resolve(args.site || '.');
const out = args.out || 'capture.wav';
const start = parseFloat(args.start || '20'), seconds = parseFloat(args.seconds || '30');
const gesture = args.gesture || 'click';
const size = (args.size || '1280x720').split('x').map(Number);

const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json',
                '.ogg': 'audio/ogg', '.png': 'image/png' };
const server = http.createServer(function (req, res) {
  let p = decodeURIComponent(req.url.split('?')[0]);
  if (p.endsWith('/')) p += 'index.html';
  const file = path.join(site, p);
  if (!file.startsWith(site) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Content-Length': fs.statSync(file).size });
  fs.createReadStream(file).pipe(res);
});

function wav(channels, rate) {
  const n = channels[0].length, buf = Buffer.alloc(44 + n * 4);
  buf.write('RIFF', 0); buf.writeUInt32LE(36 + n * 4, 4); buf.write('WAVEfmt ', 8); buf.writeUInt32LE(16, 16);
  buf.writeUInt16LE(1, 20); buf.writeUInt16LE(2, 22); buf.writeUInt32LE(rate, 24); buf.writeUInt32LE(rate * 4, 28);
  buf.writeUInt16LE(4, 32); buf.writeUInt16LE(16, 34); buf.write('data', 36); buf.writeUInt32LE(n * 4, 40);
  for (let i = 0; i < n; i++) for (let c = 0; c < 2; c++) {
    buf.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(channels[c][i] * 32767))), 44 + i * 4 + c * 2);
  }
  return buf;
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

(async function () {
  // puppeteer-core is an ES module: PUPPETEER names its entry file (import() ignores NODE_PATH)
  const puppeteer = (await import(process.env.PUPPETEER || 'puppeteer-core')).default;
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  const url = 'http://127.0.0.1:' + server.address().port + '/' + (args.page || '') + '?' + (args.query || '');
  const flags = ['--no-sandbox', '--use-angle=vulkan', '--enable-features=Vulkan', '--enable-gpu', '--ignore-gpu-blocklist',
                 '--window-size=' + size.join(','), '--mute-audio'];
  if (gesture === 'policy') flags.push('--autoplay-policy=no-user-gesture-required');
  else flags.push('--autoplay-policy=document-user-activation-required');
  const browser = await puppeteer.launch({ executablePath: process.env.CHROME, headless: 'new', args: flags,
                                           defaultViewport: { width: size[0], height: size[1] }, protocolTimeout: 600000 });
  let code = 0;
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on('pageerror', (e) => errors.push(String(e)));
    page.on('console', (m) => { if (/ACSND|Web sound/.test(m.text())) console.error(m.text()); });
    await page.goto(url, { waitUntil: 'domcontentloaded' });
    await page.waitForFunction('window.acweb && window.acweb.levelLoaded', { timeout: 180000, polling: 250 });
    const before = await page.evaluate('JSON.stringify(window.acweb.sound)');
    if (gesture === 'click') {
      await sleep(500);
      await page.click('#sndHint');
    } else if (gesture === 'policy') {
      await page.evaluate('Module.acSound && Module.acSound.enable(true)');
    }
    await sleep(Math.max(0, start * 1000));
    const ok = await page.evaluate('!!(Module.acSound && Module.acSound.startCapture())');
    await sleep(seconds * 1000);
    if (args.shot) await page.screenshot({ path: args.shot });
    const res = ok ? await page.evaluate(function () {
      const c = Module.acSound.stopCapture();
      const b64 = function (f32) {
        const u8 = new Uint8Array(f32.buffer); let s = '';
        for (let i = 0; i < u8.length; i += 32768) s += String.fromCharCode.apply(null, u8.subarray(i, i + 32768));
        return btoa(s);
      };
      return { rate: c.rate, l: b64(c.channels[0]), r: b64(c.channels[1]) };
    }) : null;
    const info = await page.evaluate('JSON.stringify({renderer: acweb.renderer, sound: acweb.sound, result: acweb.result, state: acweb.state})');
    const report = JSON.parse(info);
    report.soundBefore = JSON.parse(before);
    report.errors = errors;
    if (res) {
      const dec = (s) => { const b = Buffer.from(s, 'base64'); return new Float32Array(b.buffer, b.byteOffset, b.length / 4); };
      const ch = [dec(res.l), dec(res.r)];
      let peak = 0, sum = 0;
      for (const c of ch) for (let i = 0; i < c.length; i++) { const a = Math.abs(c[i]); if (a > peak) peak = a; sum += a * a; }
      fs.writeFileSync(out, wav(ch, res.rate));
      report.seconds = ch[0].length / res.rate; report.peak = peak; report.rms = Math.sqrt(sum / (2 * ch[0].length || 1)); report.wav = out;
    }
    console.log(JSON.stringify(report));
  } catch (e) {
    console.error('capture_audio: ' + e);
    code = 1;
  } finally {
    await browser.close();
    server.close();
  }
  process.exit(code);
})();
