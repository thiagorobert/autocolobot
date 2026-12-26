// ladder-rule.js: the quality ladder's rule for a slow page, with made-up readings (acweb.ladderFeed(ms, now, cpu)).
//   capture.mjs --site <battle|duel|play site> --out <dir> --no-shots --query auto=1 --eval capture/ladder-rule.js
// Prints JSON: { mode, ok, checks: [[name, pass, detail]...], steps }. Needs the ladder on: auto=1 (capture.mjs fixes the picture's size, which switches it off) or quality=phone.
// The rule: a slow reading with over 70 % of it inside the page is the game's own work, not the picture's.
//   battle: nothing moves. duel, game: down to the next rung that changes more than the resolution, resolution kept.
// A slow reading spent outside the page (the GPU) goes down the rungs as before, resolution and all.
// The game: while an interface window lies over the level (acweb.uiCovers) the rung is held, up and down.
// A rung climbed to and left in its trial by a far too slow reading is barred for the page load; a phone stores it
// for a week (run it once more with --query quality=phone for those checks).
// (int20) The slide rule, desktops with a GPU: a step down that gains nothing is taken back (checks 8 to 10).
// A step up that does not hold its trial: tried again after ten minutes, an hour, six hours.
(async function () {
  // (the ladder starts a moment after the level is shown: up to 10 s for it)
  for (let k = 0; k < 100 && !acweb.ladderFeed; k++) await new Promise(function (r) { setTimeout(r, 100); });
  const checks = [], mode = acweb.mode, battle = mode !== 'duel' && mode !== 'play';
  const ck = function (name, pass, detail) { checks.push([name, !!pass, detail]); };
  if (!acweb.ladderFeed) return JSON.stringify({ mode: mode, ok: false, checks: [['the ladder runs (quality auto)', false, { auto: acweb.auto }]] });
  let now = 1000;
  // (the game asks the engine whether a window lies over the level, acweb.uiCovers: the made-up readings come with a made-up answer)
  const realCover = acweb.uiCovers, coveredNow = realCover ? realCover() : null;
  let cover = false;
  if (realCover) acweb.uiCovers = function () { return cover; };
  const feed = function (n, ms, cpu) { for (let k = 0; k < n; k++) { acweb.ladderFeed(ms, now, cpu); now += 1000; } return { rung: acweb.rung, scale: acweb.scale }; };
  // (int20) gpu(n, ms, cpu): slow readings on a machine where a step down pays: each rung down makes the frames a
  // quarter faster. A desktop keeps a step down only when it gains (the slide rule and the floor, checks 8 to 11);
  // a constant reading is what a browser kept waiting by other programs gives, and that is check 8's case.
  const gpu = function (n, ms, cpu) {
    const r0 = acweb.rung;
    for (let k = 0; k < n; k++) feed(1, ms * Math.pow(0.75, Math.max(0, acweb.rung - r0)), cpu);
    return { rung: acweb.rung, scale: acweb.scale };
  };
  let last = 0;                                     // the ladder's last rung: where far too slow readings end
  feed(8, 16, 4);                                   // past the readings that are not read after the start
  const a = { rung: acweb.rung, scale: acweb.scale };
  // 1. slow, 36 of 40 ms inside the page, for 12 s
  // (int20: readings that get a quarter faster with each rung, as where fewer draws do pay; a desktop takes back steps that gain nothing, check 8)
  const own = function (n, ms, share) {
    const r0 = acweb.rung;
    for (let k = 0; k < n; k++) { const m = ms * Math.pow(0.75, Math.max(0, acweb.rung - r0)); feed(1, m, m * share); }
    return { rung: acweb.rung, scale: acweb.scale };
  };
  const b = battle ? feed(12, 40, 36) : own(12, 40, 0.9);
  const held = acweb.autoQuality.filter(function (q) { return /^held on/.test(q.step); }).length;
  const kept = acweb.autoQuality.filter(function (q) { return /resolution kept/.test(q.why || ''); }).length;
  if (battle) {
    ck('battle, slow inside the page: the rung stays', b.rung === a.rung, { from: a, to: b });
    ck('battle: and it is logged once', held === 1, { held: held });
  } else {
    ck(mode + ', slow inside the page: the resolution stays', b.scale === a.scale, { from: a, to: b });
    ck(mode + ': the other settings still go down', b.rung > a.rung && kept >= 1, { from: a, to: b, kept: kept });
    ck(mode + ': and stop where the rungs below only lower the resolution', held <= 1, { held: held });
  }
  // 2. fast again for 40 s: back up (the retry times are 20 s and more)
  const c = feed(40, 12, 3);
  if (!battle) ck(mode + ', fast again: back up', c.rung < b.rung, { from: b, to: c });
  // 3. slow outside the page (the GPU), 5 of 40 ms inside: down, and the resolution with it
  const d = gpu(12, 40, 5);
  ck(mode + ', slow outside the page: the rung goes down', d.rung > c.rung, { from: c, to: d });
  ck(mode + ': and the resolution with it', d.scale < c.scale, { from: c, to: d });
  // 4. a reading without the page's share (the old tests' feed) counts as the picture's
  const e0 = { rung: acweb.rung, scale: acweb.scale };
  feed(40, 12); const e1 = feed(1, 12); const e = gpu(4, 60);
  ck(mode + ', no page share given: down as before', e.rung > e1.rung, { before: e0, up: e1, to: e });
  last = e.rung;
  // 5. the game: an interface window over the level (the editor, the SatCom, a dialog). The rung is held: fast
  //    readings under it do not climb, slow ones do not go down; once it has gone, two readings more, then as before
  if (mode === 'play') {
    feed(6, 12, 3);                                  // five fast readings in hand: the next one would climb if nothing else forbade it
    const f0 = { rung: acweb.rung, scale: acweb.scale }, n0 = acweb.autoQuality.length;
    cover = true;
    const f1 = feed(200, 8, 2);                      // 200 s of fast frames under the window (past every retry time)
    ck('play, a window over the level: fast readings do not climb', f0.rung > 0 && f1.rung === f0.rung && f1.scale === f0.scale, { from: f0, to: f1 });
    const holds = acweb.autoQuality.slice(n0);
    ck('play: and it is logged once', holds.length === 1 && /^held on .*window/.test(holds[0].step), { steps: holds.map(function (q) { return q.step; }) });
    cover = false;
    const f2 = feed(2, 12, 3);
    ck('play, the window gone: the two readings after it are not read', f2.rung === f0.rung && acweb.autoQuality.length === n0 + 1, { to: f2 });
    const f3 = feed(8, 12, 3);
    ck('play, the window gone: fast readings climb again', f3.rung < f0.rung, { from: f0, to: f3 });
    cover = true;
    const f4 = feed(12, 90, 5);                      // far too slow, and not on the last rung
    ck('play, a window over the level: slow readings do not go down', f3.rung < last && f4.rung === f3.rung && f4.scale === f3.scale, { from: f3, to: f4, last: last });
    cover = false;
    const f5 = gpu(6, 90, 5);
    ck('play, the window gone: slow readings go down again', f5.rung > f4.rung, { from: f4, to: f5 });
    ck('play: the engine\'s own answer on a level with no window up is "not covered"', coveredNow === false, { covered: coveredNow });
    acweb.uiCovers = realCover;
  } else if (realCover) {
    cover = true;
    const g0 = feed(40, 12, 3), g1 = gpu(4, 60);
    ck(mode + ': no interface windows here, the rule is the game\'s alone', g1.rung > g0.rung && realCover() === false, { from: g0, to: g1 });
    acweb.uiCovers = realCover;
  }
  // 6. a rung climbed to and left during its trial by a reading far too slow is not tried again in this page load;
  //    under the phone preset it is kept in the store for a week (acweb.ladderStore: a made-up store here; made-up
  //    readings never reach the real one)
  {
    const HOUR = 3600e3, phone = acweb.preset === 'phone', realStore = acweb.ladderStore;
    const fake = { v: null, get: function () { return this.v; }, set: function (v) { this.v = v; } };
    acweb.ladderStore = fake;
    acweb.ladderRecall();                            // (a new page load with nothing stored: no rung barred)
    const climbOne = function () {                   // fast readings until the page climbs one rung; the rung, or -1
      now += 2 * HOUR;                               // (past every retry time)
      const r0 = acweb.rung;
      for (let k = 0; k < 40 && acweb.rung === r0; k++) feed(1, 12, 3);
      return acweb.rung === r0 - 1 ? acweb.rung : -1;
    };
    // after its trial (three readings), a far too slow reading takes the rung away but does not bar it
    const m = climbOne();
    feed(4, 12, 3); feed(1, 150, 5);
    ck(mode + ', far too slow after the trial: down, the rung is not barred', m >= 0 && acweb.rung > m && acweb.ladderBarred[m] === false, { rung: m, now: acweb.rung, barred: acweb.ladderBarred.slice() });
    // in its trial: barred
    const k = climbOne();
    feed(1, 12, 3); const h0 = feed(1, 150, 5);
    ck(mode + ', far too slow in the trial: down, and the rung is barred', k >= 0 && h0.rung > k && acweb.ladderBarred[k] === true, { rung: k, to: h0, barred: acweb.ladderBarred.slice() });
    now += 2 * HOUR;
    const h1 = feed(80, 12, 3);
    ck(mode + ': a barred rung is not tried again, the one under it is', h1.rung === k + 1, { barred: k, to: h1 });
    let rec = null;
    try { rec = JSON.parse(fake.v); } catch (e) { rec = null; }
    if (!phone) ck(mode + ', not a phone: nothing is stored', fake.v === null, { stored: fake.v });
    else {
      ck(mode + ', phone: the barred rung is stored', !!rec && rec.v === 1 && typeof rec.bars[k] === 'number' && Object.keys(rec.bars).length === 1, { stored: fake.v });
      const recall = function (change) { const j = JSON.parse(JSON.stringify(rec)); change(j); fake.v = typeof j.raw === 'string' ? j.raw : JSON.stringify(j); return acweb.ladderRecall().slice(); };
      const day = 86400e3;
      const r1 = recall(function () {});
      ck('phone, the next visit: the stored rung is barred from the start', r1[k] === true && r1.filter(Boolean).length === 1, { barred: r1 });
      now += 2 * HOUR;
      const h2 = feed(40, 12, 3);
      ck('phone, the next visit: and not tried', h2.rung === k + 1, { to: h2 });
      const r2 = recall(function (j) { j.bars[k] -= 8 * day; });
      ck('phone: a stored rung older than a week is forgotten', r2.every(function (x) { return !x; }), { barred: r2 });
      const r3 = recall(function (j) { j.bars[k] -= 6 * day; });
      ck('phone: six days old, still barred', r3[k] === true, { barred: r3 });
      const r4 = recall(function (j) { j.v = 2; }), r5 = recall(function (j) { j.sig += 'x'; }), r6 = recall(function (j) { j.raw = '{not json'; }),
            r7 = recall(function (j) { j.bars[k] += 2 * day; }), r8 = recall(function (j) { j.bars = { 99: Date.now(), x: 1 }; });
      ck('phone: another version, another ladder, a broken or impossible record bar nothing', [r4, r5, r6, r7, r8].every(function (r) { return r.every(function (x) { return !x; }); }), { v: r4, sig: r5, broken: r6, future: r7, rungs: r8 });
    }
    acweb.ladderStore = realStore;
    let real = 'no storage';
    try { real = localStorage.getItem('acweb.ladder'); } catch (e) { /* no storage */ }
    ck(mode + ': made-up readings left the real store alone', real === null || real === 'no storage', { real: real });
    acweb.ladderRecall();
  }
  // 7. a step up that does not hold its trial (slower than what let the page climb, not far too slow): the rung is
  //    tried again after ten minutes, then after an hour, then after six (2026-12-23; ten minutes every time before)
  {
    const MIN = 60, HOUR = 3600;                     // (in readings: one a second)
    const fails = function () { return acweb.autoQuality.filter(function (q) { return q.why === 'the step up did not hold'; }).length; };
    gpu(4, 60);                                      // room above: down a rung or more
    now += 24 * HOUR * 1000;                         // past every retry time
    const r0 = acweb.rung, n0 = fails();
    for (let k = 0; k < 40 && acweb.rung === r0; k++) feed(1, 12, 3);
    const m = acweb.rung;
    const fail = function () { feed(1, 12, 3); return feed(1, 30, 3).rung; };   // (the reading after a step is not read)
    // fast readings, one a second, until the page leaves the rung it fell back to: how many it took, and where to
    const wait = function (most) { let n = 0; while (n < most && acweb.rung === r0) { feed(1, 12, 3); n++; } return { after: n, rung: acweb.rung }; };
    const t1 = fail();
    ck(mode + ', a step up that does not hold: taken back', m === r0 - 1 && t1 === r0 && fails() === n0 + 1, { from: r0, up: m, back: t1, fails: fails() - n0 });
    const w1 = wait(2 * HOUR);
    ck(mode + ': tried again after ten minutes, not before', w1.rung === m && w1.after >= 10 * MIN - 5 && w1.after <= 10 * MIN + 20, w1);
    const t2 = fail(), w2 = wait(8 * HOUR);
    ck(mode + ', the second time: after an hour, not before', t2 === r0 && w2.rung === m && w2.after >= HOUR - 5 && w2.after <= HOUR + 20, { back: t2, then: w2 });
    const t3 = fail(), w3 = wait(8 * HOUR);
    ck(mode + ', the third time: after six hours, not before', t3 === r0 && w3.rung === m && w3.after >= 6 * HOUR - 5 && w3.after <= 6 * HOUR + 20, { back: t3, then: w3 });
    const t4 = fail(), w4 = wait(8 * HOUR);
    ck(mode + ', from then on: six hours each time', t4 === r0 && w4.rung === m && w4.after >= 6 * HOUR - 5 && w4.after <= 6 * HOUR + 20 && fails() === n0 + 4, { back: t4, then: w4, fails: fails() - n0 });
  }
  // 8. (int20) the slide rule. Thiago's desktop, 12-26: a browser kept waiting by other programs, frames of about
  //    55 ms with 6 of them inside the page, whatever the rung. A desktop with a GPU: one try down, no gain, straight
  //    back to the rung and the resolution it began at, and held there. A phone (and the low preset): as before, down.
  {
    const HOUR = 3600e3;
    const noGain = function () { return acweb.autoQuality.filter(function (q) { return /^no gain/.test(q.why || ''); }).length; };
    const bottom = acweb.ladderBarred.length - 1;
    now += 24 * HOUR;
    for (let k = 0; k < 300 && acweb.rung > bottom - 2; k++) feed(1, 12, 3);   // (room below: the checks before may have ended on the last rung)
    gpu(16, 34, 5);                                  // (down a rung or two by steps that pay, and settled there: not a rung just climbed to)
    if (!acweb.ladderSlide) { now += 24 * HOUR; for (let k = 0; k < 300 && acweb.rung > bottom - 2; k++) feed(1, 12, 3); }   // (a phone follows that slowdown to the last rung: room below again, once the climb's retry time is over)
    now += 24 * HOUR;
    const s0 = { rung: acweb.rung, scale: acweb.scale }, n0 = acweb.autoQuality.length, g0 = noGain();
    const s1 = feed(30, 55, 6);
    const steps = acweb.autoQuality.slice(n0), deepest = Math.max.apply(null, [s0.rung].concat(steps.map(function (q) { return q.rung; })));
    if (acweb.ladderSlide && !battle) {
      ck(mode + ', slow outside the page and no gain from the steps: back where it began', s0.rung < bottom && s1.rung === s0.rung && s1.scale === s0.scale && noGain() === g0 + 1, { from: s0, to: s1, steps: steps.map(function (q) { return q.step + ' [' + q.why + ']'; }) });
      ck(mode + ': after one try down, and then held', steps.length === 2 && deepest > s0.rung, { steps: steps.length, deepest: deepest });
      // 9. held is not for ever: tried again after a minute, then after three (a heavier scene may be the picture)
      const s2 = feed(60, 55, 6), again = noGain() - g0;
      const s3 = feed(100, 55, 6), still = noGain() - g0;
      const s4 = feed(120, 55, 6), third = noGain() - g0;
      ck(mode + ': tried again after a minute, with the same end', again === 2 && s2.rung === s0.rung && s2.scale === s0.scale, { tries: again, to: s2 });
      ck(mode + ': the third try only after three minutes more', still === 2 && third === 3 && s4.rung === s0.rung && s3.scale === s0.scale, { after190s: still, after310s: third, to: s4 });
      // 10. the load ends: fast frames end the hold; a slowdown that is the picture's (the steps gain) is followed again
      const u0 = feed(8, 12, 3), n1 = acweb.autoQuality.length;
      ck(mode + ', frames good again: never under where it began', u0.rung <= s0.rung && u0.scale >= s0.scale, { from: s0, to: u0 });
      // 11. the same with the frames slow inside the page (the browser's share counted as the page's: what the
      //     starved test browser showed): no gain, back, held
      now += 24 * HOUR; gpu(16, 34, 5); now += 24 * HOUR;
      const v0 = { rung: acweb.rung, scale: acweb.scale }, gv = noGain();
      const v1 = feed(30, 60, 48);
      ck(mode + ', slow inside the page and no gain from the steps: back where it began too', v1.rung === v0.rung && v1.scale === v0.scale && noGain() === gv + 1, { from: v0, to: v1 });
      feed(8, 12, 3);
      const u1 = gpu(12, 45, 5);
      ck(mode + ': and a slowdown that the steps do mend is followed down', u1.rung > u0.rung && u1.scale < u0.scale && noGain() === g0 + 4, { from: u0, to: u1, steps: acweb.autoQuality.slice(n1).map(function (q) { return q.step + ' [' + q.why + ']'; }) });
    } else if (!battle) {
      ck(mode + ', phone or low preset, slow outside the page: down as before, no slide rule', s1.rung > s0.rung && noGain() === 0, { from: s0, to: s1, slide: acweb.ladderSlide, bottom: bottom, barred: acweb.ladderBarred });
    } else {
      ck('battle, slow outside the page for 30 s: ' + (acweb.ladderSlide ? 'back where it began' : 'down as before'), acweb.ladderSlide ? (s1.rung === s0.rung && s1.scale === s0.scale) : s1.rung > s0.rung, { from: s0, to: s1, slide: acweb.ladderSlide, bottom: bottom, barred: acweb.ladderBarred });
    }
  }
  return JSON.stringify({ mode: mode, ok: checks.every(function (x) { return x[1]; }), checks: checks,
                          steps: acweb.autoQuality.map(function (q) { return q.step.slice(0, 40) + ' [' + (q.why || '') + '] ' + Math.round(q.scale * 100) + '%'; }) });
})()
