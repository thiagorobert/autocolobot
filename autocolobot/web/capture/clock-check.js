// clock-check.js: the game time beside the title (duel and battle pages), on a fresh page load:
//   capture.mjs --site <duel|battle site> --out <dir> --no-shots [--mobile 412x915@2.625] --eval capture/clock-check.js
// Prints JSON: { mode, ok, checks: [[name, pass, detail]...] }.
// 1. The clock is shown as m:ss with digits of one width, inside the window, right of the title, on no other part of the bar.
// 2. At speeds 1, 2, 4 and 8 it shows the engine's game time at every frame (this frame's or the one before), and its
//    text was written once per game second, no more.
// 3. Frozen game: the text stands and is not written.
// 4. Duel: after the result it shows the time the game ended at and stands, though the battlefield's time runs on.
(async function () {
  const checks = [], mode = acweb.mode;
  const ck = function (name, pass, detail) { checks.push([name, !!pass, detail]); };
  const el = document.getElementById('clock');
  const frame = function () { return new Promise(function (r) { requestAnimationFrame(r); }); };
  const text = function (t) { const s = Math.floor(t); return Math.floor(s / 60) + ':' + (s % 60 < 10 ? '0' : '') + s % 60; };
  for (let k = 0; k < 300 && el.classList.contains('hidden'); k++) await frame();
  const cs = getComputedStyle(el), r = el.getBoundingClientRect(), tr = document.getElementById('title').getBoundingClientRect();
  ck('shown as m:ss', !el.classList.contains('hidden') && /^\d+:\d\d$/.test(el.textContent), el.textContent);
  ck('digits of one width', /tabular-nums/.test(cs.fontVariantNumeric), cs.fontVariantNumeric);
  ck('inside the window', r.width > 0 && r.left >= 0 && r.top >= 0 && r.right <= innerWidth + 0.5 && r.bottom <= innerHeight + 0.5,
    [r.left, r.top, r.right, r.bottom, innerWidth, innerHeight].map(Math.round));
  ck('right of the title, on its line', r.left >= tr.right - 0.5 && Math.abs((r.top + r.bottom) / 2 - (tr.top + tr.bottom) / 2) < 4, [Math.round(tr.right), Math.round(r.left)]);
  // (the text itself, not the stretched box: on a narrow window the clock's box takes the rest of the title's row)
  const range = document.createRange(); range.selectNodeContents(el);
  const tx = range.getBoundingClientRect(), over = [];
  for (const o of document.getElementById('bar').children) {
    if (o === el) continue;
    const q = o.getBoundingClientRect();
    if (q.width > 0 && q.height > 0 && q.left < tx.right - 0.5 && q.right > tx.left + 0.5 && q.top < tx.bottom - 0.5 && q.bottom > tx.top + 0.5) over.push(o.id || o.tagName);
  }
  ck('on no other part of the bar', over.length === 0, over);
  ck('readable size', parseFloat(cs.fontSize) >= 11 && tx.height >= 11, [cs.fontSize, Math.round(tx.height)]);

  let writes = 0;
  new MutationObserver(function (l) { writes += l.length; }).observe(el, { childList: true, characterData: true, subtree: true });
  for (const sp of [1, 2, 4, 8]) {
    Module._acweb_speed(sp);
    for (let k = 0; k < 10; k++) await frame();
    await Promise.resolve();
    const w0 = writes, s0 = el.textContent, t0 = performance.now(), g0 = Module._acweb_gametime();
    let prev = g0, bad = 0, n = 0, first = null;
    while (performance.now() - t0 < 2500) {
      await frame();
      const g = Module._acweb_gametime(), shown = el.textContent;
      n++;
      if (shown !== text(g) && shown !== text(prev)) { bad++; if (!first) first = [shown, g, prev]; }
      prev = g;
    }
    await new Promise(function (res) { setTimeout(res, 0); });
    const secs = [], last = el.textContent;
    let crossed = 0;
    for (let s = Math.floor(g0) + 1; s <= Math.floor(prev); s++) crossed++;
    // the clock may be one frame behind at either end of the window: one write more or less
    ck('speed ' + sp + ': the engine\'s time at every frame', bad === 0 && n > 20, { frames: n, wrong: bad, first: first, from: s0, to: last, gameS: Math.round((prev - g0) * 10) / 10 });
    ck('speed ' + sp + ': one write per game second', Math.abs((writes - w0) - crossed) <= 1 && crossed >= 1, { writes: writes - w0, seconds: crossed });
  }
  Module._acweb_freeze(1);
  for (let k = 0; k < 5; k++) await frame();
  const wf = writes, sf = el.textContent, gf = Module._acweb_gametime();
  for (let k = 0; k < 90; k++) await frame();
  ck('frozen: the text stands, not written', writes === wf && el.textContent === sf && Module._acweb_gametime() === gf && sf === text(gf), { text: sf, writes: writes - wf, t: gf });
  Module._acweb_freeze(0);
  for (let k = 0; k < 90; k++) await frame();
  ck('running again', el.textContent === text(Module._acweb_gametime()) || writes > wf, el.textContent);

  if (mode === 'duel' && !window.__clockNoEnd) {
    Module._acweb_speed(8);
    const t0 = performance.now();
    while (!acweb.result && performance.now() - t0 < 400000) await new Promise(function (res) { setTimeout(res, 250); });
    for (let k = 0; k < 30; k++) await frame();
    const we = writes, se = el.textContent, ge = Module._acweb_gametime();
    await new Promise(function (res) { setTimeout(res, 3000); });
    for (let k = 0; k < 5; k++) await frame();
    ck('after the result: the end time, standing', !!acweb.result && se === text(acweb.gameSeconds) && el.textContent === se && writes === we,
      { text: el.textContent, ended: acweb.gameSeconds, duel: acweb.duel && { winner: acweb.duel.winner, reason: acweb.duel.reason }, stayed: acweb.stayed, timeNow: Module._acweb_gametime(), timeThen: ge });
  }
  return JSON.stringify({ mode: mode, ok: checks.every(function (c) { return c[1]; }), checks: checks, status: document.getElementById('status').textContent });
})()
