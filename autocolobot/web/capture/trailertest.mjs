#!/usr/bin/env node
// The trailer on the pages (web/actrailer.js; README "The trailer"): what a visitor does with it, in a headless browser.
//
//   node trailertest.mjs --base http://127.0.0.1:8777/ --out <dir> --playwright <dir with playwright-core>
//                        [--page battle|duel|live] [--browser chrome|firefox] [--layout desktop|phone|land]
//                        [--mode ui|same] [--seed 1001] [--variant <game>] [--at 60,100,130] [--hold 5] [--chrome <binary>]
//
// --base is the battle page's address; the duel is at <base>duel/, the live page at <base>live/ (as on thiago.pub).
// The server should answer byte ranges (web/serve.py does): the end of the video is reached by a jump.
// --mode ui (default): nothing of the video before a click; the card (battle: shown, where it lies, gone by itself,
//   never again once closed or the trailer opened); the trailer opens from the card and the bar's button, plays with
//   sound, the game stands still and its mixer is suspended meanwhile and both go on afterwards; Escape, the cross,
//   a click beside it; keyboard alone; the end's two buttons; reduced motion; no console errors. Pictures in --out.
// --mode same (duel): the same seed twice at four times the speed, once left alone and once with the trailer opened
//   at the game times of --at (seconds; choose firefights) for --hold real seconds each: every simulation step's line
//   (?dettrace=1) and every referee line must be equal up to the result.
// Out: trailertest.json; exit 1 if a check failed.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const args = {};
for (let i = 2; i < process.argv.length; i += 2) args[process.argv[i].replace(/^--/, '')] = process.argv[i + 1];
if (!args.base || !args.out || !args.playwright) { console.error('usage: trailertest.mjs --base <url> --out <dir> --playwright <dir> [options] (see the head of the file)'); process.exit(2); }
const kind = args.page || 'battle', browserName = args.browser || 'chrome', layout = args.layout || 'desktop', mode = args.mode || 'ui';
const base = args.base.replace(/\/?$/, '/'), pageUrl = base + (kind === 'battle' ? '' : kind + '/');
fs.mkdirSync(args.out, { recursive: true });
const require = createRequire(path.resolve(args.playwright) + '/x.js');
const pw = require('playwright-core');
const chromePath = args.chrome || (function () {
  const d = path.join(process.env.HOME, '.cache/puppeteer/chrome');
  return path.join(d, fs.readdirSync(d).sort().pop(), 'chrome-linux64/chrome');
})();
const browser = browserName === 'firefox'
  ? await pw.firefox.launch({ headless: true, firefoxUserPrefs: { 'webgl.force-enabled': true, 'layers.acceleration.force-enabled': true, 'gfx.webrender.all': true, 'media.autoplay.default': 0 } })
  : await pw.chromium.launch({ executablePath: chromePath, headless: true, args: ['--no-sandbox', '--headless=new', '--ignore-gpu-blocklist', '--enable-gpu', '--use-angle=' + (args.angle || 'gl-egl')] });
const VIEW = { desktop: { width: Number(args.width || 1440), height: Number(args.height || 900) }, phone: { width: Number(args.width || 412), height: 915 }, land: { width: 915, height: 412 } }[layout];
const ctxOpts = function (extra) {
  const o = { viewport: VIEW, ...(layout === 'desktop' ? { screen: { width: 1920, height: 1080 } } : {}), ...extra };
  if (layout !== 'desktop') Object.assign(o, { deviceScaleFactor: browserName === 'firefox' ? 1 : 2.625, hasTouch: true }, browserName === 'firefox' ? {} : { isMobile: true });
  return o;
};
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const checks = []; let failed = 0;
const check = function (name, ok, detail) {
  checks.push({ name, ok: !!ok, detail });
  if (!ok) failed++;
  console.log((ok ? 'ok   ' : 'FAIL ') + name + (detail !== undefined ? ' ' + JSON.stringify(detail) : ''));
};
const KNOWN = /Failed to load resource|shadow|GL_INVALID|WebGL: INVALID|favicon|Automatic fallback to software|GPU stall/i;      // (the pages' known shadow-pass messages)

async function open(ctx, query, log) {
  const page = await ctx.newPage();
  page.reqs = []; page.errors = [];
  page.on('request', (r) => page.reqs.push(r.url().replace(base, '')));
  page.on('response', (r) => { if (r.status() >= 400) page.errors.push(r.status() + ' ' + r.url()); });
  page.on('pageerror', (e) => page.errors.push('pageerror: ' + e.message));
  page.on('console', (m) => { const t = m.text(); if (log) log(t); if (m.type() === 'error' && !KNOWN.test(t)) page.errors.push(t.slice(0, 200)); });
  await page.goto(pageUrl + (query ? '?' + query : ''));
  return page;
}
// the page's game: the page itself, or the live page's frame
const game = (page, fn, arg) => page.evaluate(([f, a, live]) => {
  let w = window;
  if (live) { const fr = document.querySelector('#frameBox iframe'); w = fr && fr.contentWindow; }
  return w && w.acweb ? (0, eval)('(' + f + ')').call(null, w.acweb, a) : null;
}, [fn.toString(), arg, kind === 'live']);
const trl = (page, fn) => page.evaluate(([f, live]) => { const t = live ? window.aclive && aclive.trailer : window.acweb && acweb.trailer; return t ? (0, eval)('(' + f + ')')(t) : null; }, [fn.toString(), kind === 'live']);
async function until(what, ms, step) {
  const end = Date.now() + ms;
  for (;;) { const v = await what(); if (v) return v; if (Date.now() > end) return null; await sleep(step || 200); }
}
const loaded = (page) => until(() => game(page, (a) => a.levelLoaded && a.state === 'running' && a.gameTime() > 0.5), 180000, 500);
const vid = (page) => page.evaluate(() => { const v = document.querySelector('#trl video'); return v ? { t: v.currentTime, paused: v.paused, muted: v.muted, vol: v.volume, ready: v.readyState, w: v.videoWidth, src: v.currentSrc.split('/').pop(), dur: v.duration, err: v.error && v.error.message, seekable: v.seekable.length ? v.seekable.end(0) : 0 } : null; });
const shot = (page, name) => page.screenshot({ path: path.join(args.out, name + '.png') });
const videoReqs = (page) => page.reqs.filter((u) => /trailer-(1080|720|poster)\./.test(u));

async function ui() {
  const tag = kind + '-' + layout + (args.width ? args.width : '') + (browserName === 'firefox' ? '-ff' : '');
  let ctx = await browser.newContext(ctxOpts());
  const q = (kind === 'live' ? 'match=23&sound=1' : 'seed=1001&sound=1') + '&trailer=1';
  let page = await open(ctx, q);
  check('the game runs', await loaded(page));
  check('before a click: no request for the video or the poster', videoReqs(page).length === 0, page.reqs.filter((u) => /trailer/.test(u)));
  const btnSel = kind === 'live' ? '#bTrailer' : '#trlBtn';
  const bar = await page.evaluate((sel) => {
    const b = document.querySelector(sel), r = b.getBoundingClientRect(), bar = b.parentElement.getBoundingClientRect();
    const kids = Array.from(b.parentElement.children).filter((e) => e.offsetParent !== null).map((e) => e.getBoundingClientRect());
    return { x: Math.round(r.left), y: Math.round(r.top), w: Math.round(r.width), h: Math.round(r.height), vw: innerWidth, barH: Math.round(bar.height),
             inView: r.width > 0 && r.left >= 0 && r.right <= innerWidth + 0.5, cut: kids.some((k) => k.right > innerWidth + 0.5 || k.left < -0.5) };
  }, btnSel);
  check('the bar has the Trailer button, inside the window, nothing of the bar cut off', bar.inView && !bar.cut, bar);

  if (kind === 'battle') {
    await until(() => page.$('#trlCard'), 12000); await sleep(600);        // (it slides in)
    const card = await until(() => page.evaluate(() => {
      const c = document.getElementById('trlCard'); if (!c) return null;
      const r = c.getBoundingClientRect(), s = document.getElementById('stage').getBoundingClientRect(), b = document.getElementById('bar').getBoundingClientRect();
      const mid = { l: s.left + s.width / 3, r: s.right - s.width / 3, t: s.top + s.height / 3, b: s.bottom - s.height / 3 };
      const hits = (o) => r.left < o.r && r.right > o.l && r.top < o.b && r.bottom > o.t;
      return { rect: [r.left, r.top, r.width, r.height].map(Math.round), text: c.innerText.replace(/\s+/g, ' ').trim(), middle: hits(mid), bar: r.top < b.bottom && r.bottom > b.top,
               inStage: r.left >= s.left && r.right <= s.right + 0.5 && r.bottom <= s.bottom + 0.5, share: Math.round(100 * r.width * r.height / (s.width * s.height)) };
    }), 12000);
    check('first visit: the card shows', !!card, card);
    if (card) {
      check('the card says "Watch the trailer", 29 seconds, with a cross', /Watch the trailer/.test(card.text) && /29 seconds/.test(card.text) && /\u00d7/.test(card.text), card.text);
      check('the card lies in a corner: not over the middle third, not over the bar, inside the picture', !card.middle && !card.bar && card.inStage, card);
      await sleep(700);
      check('with the card only its small picture was fetched', videoReqs(page).length === 0 && page.reqs.some((u) => /trailer-card\./.test(u)));
      await shot(page, tag + '-card');
      const t0 = await game(page, (a) => a.gameTime());
      await page.click('#trlCard .play');
      await afterOpen(page, tag, 'card', t0);
      await page.keyboard.press('Escape');
      await afterClose(page, 'Escape');
      check('the card is gone once the trailer was opened', !(await page.$('#trlCard')));
      await page.reload(); await loaded(page); await sleep(4000);
      check('next visit: no card (the trailer was watched)', !(await page.$('#trlCard')) && (await trl(page, (t) => t.card)) !== 'shown');
    }
    // closed with its cross: never again
    await ctx.close(); ctx = await browser.newContext(ctxOpts());
    page = await open(ctx, q); await loaded(page);
    check('(new visitor) the card shows', await until(() => page.$('#trlCard'), 12000));
    const g0 = await game(page, (a) => a.gameTime());
    await page.click('#trlCard .no'); await sleep(600);
    const g1 = await game(page, (a) => a.gameTime());
    check('the cross closes the card, the game goes on, no video asked for', !(await page.$('#trlCard')) && g1 > g0 && videoReqs(page).length === 0, [g0, g1]);
    await page.reload(); await loaded(page); await sleep(4000);
    check('next visit: no card (it was closed)', !(await page.$('#trlCard')));
    // left alone: gone by itself after about 15 s
    await ctx.close(); ctx = await browser.newContext(ctxOpts());
    page = await open(ctx, q); await loaded(page);
    await until(() => page.$('#trlCard'), 12000);
    const shownAt = Date.now();
    const gone = await until(async () => !(await page.$('#trlCard')), 22000, 250);
    const took = (Date.now() - shownAt) / 1000;
    check('left alone the card goes by itself after about 15 s', gone && took > 13 && took < 18, took);
    check('  and nothing of the video was asked for', videoReqs(page).length === 0);
  }

  // the bar's button, the three ways to close, the end
  const t0 = await game(page, (a) => a.gameTime());
  if (layout === 'desktop') await page.click(btnSel); else await page.tap(btnSel);
  await afterOpen(page, tag, 'button', t0);
  const box = await page.evaluate(() => { const r = document.querySelector('#trl .box').getBoundingClientRect(); return [r.left, r.top, r.right, r.bottom, innerWidth, innerHeight].map(Math.round); });
  check('the video fits the window, the line "Made with AI video from scenes of the game." is under it',
        box[0] >= 0 && box[2] <= box[4] && box[3] <= box[5] && await page.evaluate(() => { const n = document.querySelector('#trl .note'), r = n.getBoundingClientRect(); return n.textContent === 'Made with AI video from scenes of the game.' && r.bottom <= innerHeight && r.top >= document.querySelector('#trl .box').getBoundingClientRect().bottom; }), box);
  // a click beside the video
  const beside = box[1] > 30 ? [box[4] / 2, Math.max(3, box[1] / 3)] : [3, box[5] / 2];
  if (box[0] > 12) { beside[0] = box[0] / 2; beside[1] = box[5] / 2; }
  if (layout === 'desktop') await page.mouse.click(beside[0], beside[1]); else await page.touchscreen.tap(beside[0], beside[1]);
  await afterClose(page, 'a click beside the video', beside);
  await page.click(btnSel);
  await until(async () => (await vid(page) || {}).t > 0.3, 15000);
  await page.click('#trl .x');
  await afterClose(page, 'the cross');

  // keyboard alone
  await page.focus(btnSel); await page.keyboard.press('Enter');
  check('keyboard: Enter on the button opens it', await until(() => page.$('#trl'), 3000));
  const seen = [];
  for (let i = 0; i < 4; i++) { await page.keyboard.press('Tab'); seen.push(await page.evaluate(() => { const e = document.activeElement; return (e.closest('#trl') ? '' : 'OUT:') + e.tagName + (e.className ? '.' + e.className : ''); })); }
  check('keyboard: Tab stays inside the trailer', seen.every((s) => !/^OUT/.test(s)) && new Set(seen).size >= 2, seen);
  // the end: a jump to the last second
  await until(async () => (await vid(page) || {}).ready >= 1, 15000);
  const jump = await page.evaluate(() => new Promise((res) => { const v = document.querySelector('#trl video'); const to = v.duration - 1.2; v.addEventListener('seeked', () => res({ at: v.currentTime, to }), { once: true }); v.currentTime = to; setTimeout(() => res({ at: v.currentTime, to, timeout: true }), 15000); }));
  check('a jump to the end works (the server answers ranges)', Math.abs(jump.at - jump.to) < 0.5, jump);
  await page.evaluate(() => document.querySelector('#trl video').play());
  await sleep(500); await shot(page, tag + '-title');
  const over = await until(() => page.evaluate(() => document.querySelector('#trl') && document.querySelector('#trl').classList.contains('over')), 20000);
  const end = await page.evaluate(() => Array.from(document.querySelectorAll('#trl .end a, #trl .end button')).map((e) => ({ text: e.textContent, href: e.href || null, focus: e === document.activeElement })));
  check('at the end: two buttons, the first has the focus', over && end.length === 2 && end[0].focus, end);
  if (kind !== 'duel') {
    check('  "Watch a duel" and "Close"', end[0].text === 'Watch a duel' && end[1].text === 'Close' && end[0].href === base + 'duel/', end.map((e) => e.text));
    const r = await page.request.get(end[0].href);
    check('  the duel link answers', r.status() === 200 && /ACWEB_BUILD = \{.*"mode": "duel"/.test(await r.text()), r.status());
  } else check('  (duel page) "Back to the duel" and "Watch again"', end[0].text === 'Back to the duel' && end[1].text === 'Watch again', end.map((e) => e.text));
  await shot(page, tag + '-end');
  const held = await game(page, (a) => [a.gameTime(), a.holdState()]); await sleep(1500);
  const held2 = await game(page, (a) => [a.gameTime(), a.holdState()]);
  check('the game still waits at the end', held && held2 && held[0] === held2[0] && held2[1].on, [held, held2]);
  await page.keyboard.press('Enter');
  await afterClose(page, 'the end\'s first button (duel page) / Enter', undefined, kind !== 'duel');
  if (kind !== 'duel') { await page.goBack().catch(() => {}); }
  check('no console error, no script error', page.errors.length === 0, page.errors.slice(0, 5));
  await ctx.close();

  // reduced motion
  ctx = await browser.newContext(ctxOpts({ reducedMotion: 'reduce' }));
  page = await open(ctx, q); await loaded(page);
  if (kind === 'battle') await until(() => page.$('#trlCard'), 12000);
  await page.click(btnSel); await until(() => page.$('#trl'), 3000);
  const anim = await page.evaluate(() => ['#trl', '#trlCard'].map((s) => { const e = document.querySelector(s); return e ? getComputedStyle(e).animationName + '/' + getComputedStyle(e).transitionDuration : null; }));
  check('reduced motion: no animation on the trailer or the card', anim.every((a) => a === null || /^none\/0s/.test(a)), anim);
  await ctx.close();
}

async function afterOpen(page, tag, how, t0) {
  check('a click on the ' + how + ' opens the trailer', await until(() => page.$('#trl'), 3000));
  const v = await until(async () => { const s = await vid(page); return s && s.t > 1.0 ? s : null; }, 20000);
  const s = v || await vid(page);
  check('  it plays, with sound, with controls', v && !v.paused && !v.muted && v.vol === 1 && await page.evaluate(() => document.querySelector('#trl video').controls && document.querySelector('#trl video').playsInline !== false), s);
  const want = layout === 'desktop' ? /trailer-1080\./ : /trailer-720\./;
  const mp4 = page.reqs.filter((u) => /\.mp4/.test(u));
  check('  the file for this screen (' + (layout === 'desktop' ? '1080p' : '720p') + '), and only that one', s && want.test(s.src) && new Set(mp4).size === 1, [s && s.src, s && s.w]);
  const a = await game(page, (g) => [g.gameTime(), g.holdState(), g.frozenAt, g.sound && g.sound.ctx]); await sleep(2000);
  const b = await game(page, (g) => [g.gameTime(), g.holdState(), g.frozenAt, g.sound && g.sound.ctx]);
  check('  the game waits (its time stands still) and its sound is off', a && b && a[0] === b[0] && b[1].on && (kind === 'live' || b[1].frozen) && b[1].sound === false, { before: t0, a, b });
  await shot(page, tag + '-open-' + how);
}
async function afterClose(page, how, detail, leaves) {
  if (leaves) { await sleep(1500); check('"Watch a duel" goes to the duel page', /\/duel\/$/.test(page.url()), page.url()); return; }
  check(how + ' closes the trailer', await until(async () => !(await page.$('#trl')), 3000), detail);
  const a = await game(page, (g) => [g.gameTime(), g.holdState(), g.result]);
  const b = await until(async () => { const x = await game(page, (g) => [g.gameTime(), g.holdState(), g.result]); return x && (x[0] > a[0] || x[2]) && !x[1].on && x[1].sound !== false ? x : null; }, kind === 'live' ? 40000 : 6000);
  check('  the game goes on, its sound is back', !!b, { a, b });
}

// ---- the same game with and without the trailer ----
async function play(label, at) {
  const ctx = await browser.newContext(ctxOpts());
  const lines = [], cb = [];
  const page = await open(ctx, 'seed=' + (args.seed || 1001) + (args.variant ? '&variant=' + args.variant : '') + '&dettrace=1&sound=1&quality=low', (t) => {
    const d = /ACDET (.*)$/.exec(t); if (d) { lines.push(d[1]); return; }
    const m = /msg: (CB[A-Z]+ .*)$/.exec(t); if (m) cb.push(m[1].trim());
  });
  await loaded(page);
  await page.evaluate(() => { acweb.gameSpeed(1); acweb.gameSpeed(1); });
  const opened = [];
  for (const t of at) {
    const now = await until(() => game(page, (a, t) => (a.result ? -1 : a.gameTime() >= t ? a.gameTime() : null), t), 600000, 50);
    if (now < 0) break;
    await page.click('#trlBtn');
    await until(async () => (await vid(page) || {}).t > 0.2, 15000);
    const g = await game(page, (a) => a.gameTime());
    await sleep(Number(args.hold || 5) * 1000);
    const g2 = await game(page, (a) => a.gameTime());
    await page.keyboard.press('Escape');
    opened.push({ asked: t, at: g, stood: g === g2 });
  }
  const res = await until(() => game(page, (a) => a.result && { result: a.result, t: a.gameSeconds, seed: a.seed }), 900000, 500);
  await sleep(1500);
  await ctx.close();
  const upto = cb.findIndex((l) => /^CBRESULT/.test(l));
  if (args.keep === '1') fs.writeFileSync(path.join(args.out, 'steps-' + (args.variant || 'default') + '-' + (args.seed || 1001) + '-' + (at.length ? 'trailer' : 'alone') + '.txt'), lines.join('\n') + '\n');
  console.log(label + ': ' + lines.length + ' steps, ' + cb.length + ' referee lines, result ' + JSON.stringify(res) + ', trailer ' + JSON.stringify(opened));
  return { lines, cb: upto >= 0 ? cb.slice(0, upto + 1) : cb, res, opened };
}
async function same() {
  const at = (args.at || '60,100,130').split(',').map(Number);
  const a = await play('left alone', []), b = await play('with the trailer', at);
  // up to the game's end: the steps after it (the battlefield stays; the page ends the game a few steps earlier or
  // later from run to run, with or without a trailer) are no part of the game
  const endT = Math.min(a.res ? a.res.t : 0, b.res ? b.res.t : 0) - 0.05;
  const tOf = (l) => Number((/ t=([\d.]+)/.exec(l) || [])[1]);
  const cut = (ls) => { const i = ls.findIndex((l) => tOf(l) >= endT); return i < 0 ? ls : ls.slice(0, i); };
  a.lines = cut(a.lines); b.lines = cut(b.lines);
  const n = Math.min(a.lines.length, b.lines.length);
  let first = -1; for (let i = 0; i < n; i++) if (a.lines[i] !== b.lines[i]) { first = i; break; }
  const noParts = (l) => l.replace(/ parts=.*$/, '');
  let firstNp = -1; for (let i = 0; i < n; i++) if (noParts(a.lines[i]) !== noParts(b.lines[i])) { firstNp = i; break; }
  const sum = (ls) => crypto.createHash('md5').update(ls.join('\n')).digest('hex').slice(0, 12);
  check('the trailer was opened ' + at.length + ' times and the game stood still each time', b.opened.length === at.length && b.opened.every((o) => o.stood), b.opened);
  check('both games ended', a.res && b.res, [a.res, b.res]);
  check('every referee line up to the result is equal (' + a.cb.length + ' lines)', a.cb.length > 3 && a.cb.join('\n') === b.cb.join('\n'), a.cb.slice(-1));
  check('every simulation step is equal, line for line (' + n + ' steps compared, to game second ' + endT.toFixed(1) + ')', first < 0 && a.lines.length === b.lines.length && n > 1000,
        first < 0 ? { sum: sum(a.lines.slice(0, n)) } : { first, a: a.lines[first], b: b.lines[first], withoutParticles: firstNp });
  fs.writeFileSync(path.join(args.out, 'same-' + (args.variant || 'default') + '-' + (args.seed || 1001) + '.json'), JSON.stringify({ at, a: { res: a.res, steps: a.lines.length, cb: a.cb }, b: { res: b.res, steps: b.lines.length, opened: b.opened }, first }, null, 1));
}

try { if (mode === 'same') await same(); else await ui(); }
catch (e) { check('the test ran to its end', false, String(e && e.stack || e).slice(0, 600)); }
await browser.close();
fs.writeFileSync(path.join(args.out, 'trailertest-' + mode + '-' + kind + '-' + layout + '-' + browserName + '.json'), JSON.stringify({ page: pageUrl, kind, layout, browser: browserName, failed, checks }, null, 1));
console.log('trailertest: ' + (checks.length - failed) + ' of ' + checks.length + ' ok');
process.exit(failed ? 1 : 0);
