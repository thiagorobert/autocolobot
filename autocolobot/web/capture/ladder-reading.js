// ladder-reading.js: how the quality ladder reads a reading (2026-12-23), with made-up readings on a fresh page load:
//   capture.mjs --site <battle|duel|play site> --out <dir> --no-shots --query auto=1 --eval capture/ladder-reading.js
// (ladder-rule.js has the rules for the rungs themselves; both need the ladder on: auto=1 or quality=phone.)
// Prints JSON: { mode, ok, checks: [[name, pass, detail]...], steps }.
// 1. The band where neither rule moves (18.5 to 25 ms; a 90 Hz phone missing every other refresh sits at 22.2 ms):
//    six readings of the last eight there or slower, not the page's own work: one rung down as a probe. Kept where the next
//    reading is a fifth faster (the rung above is then left alone for ten minutes); else taken back at once, and that
//    rung is not probed again.
// 2. A reading is its steady frames: one long frame among the others (over three times the median, at most one
//    frame in eight) is left out of the rate and of the page's share; a reading that one long frame makes up 40 %
//    of is not read at all. acweb.ladderFeed(ms, now, cpu, frames) takes
//    the frames one by one ([[ms, ms inside the page]...]).
(async function () {
  for (let k = 0; k < 100 && !acweb.ladderFeed; k++) await new Promise(function (r) { setTimeout(r, 100); });
  const checks = [], mode = acweb.mode, battle = mode !== 'duel' && mode !== 'play';
  const ck = function (name, pass, detail) { checks.push([name, !!pass, detail]); };
  if (!acweb.ladderFeed) return JSON.stringify({ mode: mode, ok: false, checks: [['the ladder runs (quality auto)', false, { auto: acweb.auto }]] });
  let now = 1000;
  const realCover = acweb.uiCovers;
  if (realCover) acweb.uiCovers = function () { return false; };
  const at = function () { return { rung: acweb.rung, scale: acweb.scale }; };
  const feed = function (n, ms, cpu) { for (let k = 0; k < n; k++) { acweb.ladderFeed(ms, now, cpu); now += 1000; } return at(); };
  // a reading from its frames: n frames of [ms, cpu], then the listed extra frames
  const frames = function (n, ms, cpu, extra) { const f = []; for (let k = 0; k < n; k++) f.push([ms, cpu]); return f.concat(extra || []); };
  const feedFrames = function (f) {
    const sum = f.reduce(function (a, x) { return a + x[0]; }, 0), cpu = f.reduce(function (a, x) { return a + x[1]; }, 0);
    acweb.ladderFeed(sum / f.length, now, cpu / f.length, f); now += 1000;
    return at();
  };
  const steps = function () { return acweb.autoQuality.length; };
  const probes = function () { return acweb.autoQuality.filter(function (q) { return /a probe$/.test(q.why || ''); }).length; };
  feed(8, 20, 16);                                  // past the readings that are not read after the start (the page's own work: neither rule counts them)
  const a = at(), n0 = steps();

  // 1a. in the band, but the page's own work (20 of 23 ms): nothing moves
  const b0 = feed(20, 23, 20);
  ck(mode + ', neither fast nor slow, inside the page: nothing moves', b0.rung === a.rung && b0.scale === a.scale && steps() === n0, { from: a, to: b0 });
  // 1b. in the band, the picture's: five readings move nothing, the sixth is a probe one rung down
  feed(8, 20, 16);
  const b1 = feed(5, 22.2, 6), nb = steps(), b2 = feed(1, 22.2, 6);
  ck(mode + ', neither fast nor slow: five readings move nothing', b1.rung === a.rung && nb === n0, { from: a, to: b1 });
  ck(mode + ': the sixth is a probe, one rung down', b2.rung === a.rung + 1 && probes() === 1, { from: a, to: b2, probes: probes() });
  // 1c. the probe pays (22.2 -> 11.1 ms): kept, and the rung above is left alone for ten minutes
  feed(1, 14, 4);                                   // (the reading after a step is not read)
  const c0 = feed(1, 11.1, 4), c1 = feed(9 * 60, 11.1, 4);
  ck(mode + ', the probe halves the frame time: kept', c0.rung === a.rung + 1 && c1.rung === a.rung + 1, { after: c0, nineMinutes: c1 });
  let c2 = c1;
  for (let k = 0; k < 120 && c2.rung === c1.rung; k++) c2 = feed(1, 11.1, 4);
  ck(mode + ': the rung above is tried again after ten minutes', c2.rung === a.rung, { to: c2 });
  // (it does not hold there: 22.2 ms again. Back down, by the step up's own rule)
  feed(1, 14, 4); const c3 = feed(1, 22.2, 6);
  ck(mode + ': and left again when it does not hold', c3.rung === a.rung + 1, { to: c3 });
  // 1d. a probe that gains too little (23 -> 22 ms): taken back at once, resolution and all, and not tried again
  feed(1, 14, 4);
  const d0 = at(), p0 = probes(), nd = steps();
  const d1 = feed(6, 23, 6);                        // (also at the band's lower end: 19 ms)
  feed(1, 23, 6);                                   // (not read)
  const d2 = feed(1, 22, 6);
  ck(mode + ', a second probe from the rung below', d1.rung === d0.rung + 1 && probes() === p0 + 1, { from: d0, to: d1 });
  ck(mode + ', the probe gains too little: taken back at once, resolution as before', d2.rung === d0.rung && d2.scale === d0.scale, { from: d0, back: d2 });
  const d3 = feed(120, 23, 6);
  ck(mode + ': and that rung is not probed again', d3.rung === d0.rung && d3.scale === d0.scale && probes() === p0 + 1 && steps() === nd + 2, { to: d3, probes: probes() - p0, steps: steps() - nd });

  // 2a. one long frame outside the page among fast ones, three readings in a row ("67 ms per frame"): nothing moves
  const e0 = at(), ne = steps();
  let e1 = null;
  for (let k = 0; k < 3; k++) e1 = feedFrames(frames(16, 16, 4, [[817, 5]]));
  ck(mode + ', one stalled frame among fast ones: nothing moves', e1.rung === e0.rung && e1.scale === e0.scale && steps() === ne, { from: e0, to: e1 });
  // 2b. the page is slowed all at once; the first reading has a stall in it (8 frames of 25 ms + one of 817: "113 ms,
  //     19 of them inside the page"): no two rungs and the resolution for it; then the slow page's own rule
  const f1 = feedFrames(frames(8, 25, 20, [[817, 15]]));
  ck(mode + ', a stall as the page slows down: the reading with it moves nothing', f1.rung === e0.rung && f1.scale === e0.scale, { from: e0, to: f1 });
  // (int20: readings that get a quarter faster with each rung; a desktop takes back steps that gain nothing, ladder-rule.js check 8)
  const f2 = (function () { const r0 = acweb.rung; for (let k = 0; k < 6; k++) { const m = battle ? 120 : 120 * Math.pow(0.75, Math.max(0, acweb.rung - r0)); feed(1, m, m * 0.875); } return at(); })();
  if (battle) ck('battle, then slow inside the page: the rung stays', f2.rung === e0.rung && f2.scale === e0.scale, { from: e0, to: f2 });
  else ck(mode + ', then slow inside the page: down, the resolution stays', f2.rung > e0.rung && f2.scale === e0.scale, { from: e0, to: f2 });
  // 2c. every frame far too slow, outside the page: down at once, two rungs, resolution and all
  now += 48 * 3600e3;
  feed(60, 12, 3);
  const g0 = at(), g1 = feedFrames(frames(10, 100, 10));
  const gStep = acweb.autoQuality[acweb.autoQuality.length - 1] || {};
  ck(mode + ', every frame far too slow outside the page: down at once', g1.rung >= Math.min(g0.rung + 2, 8) && g1.rung > g0.rung && g1.scale <= g0.scale && gStep.why === 'far too slow', { from: g0, to: g1, why: gStep.why });
  // 2d. stalls in more than one frame of eight are the picture's rate: only the longest is left out
  now += 48 * 3600e3;
  feed(60, 12, 3);
  const h0 = at(), h1 = feedFrames(frames(6, 16, 4, [[200, 5], [200, 5], [200, 5]]));
  ck(mode + ', three frames of nine long: the rate is slow, down', h1.rung > h0.rung, { from: h0, to: h1 });
  if (realCover) acweb.uiCovers = realCover;
  return JSON.stringify({ mode: mode, ok: checks.every(function (x) { return x[1]; }), checks: checks,
                          steps: acweb.autoQuality.map(function (q) { return q.step.slice(0, 40) + ' [' + (q.why || '') + '] ' + Math.round(q.scale * 100) + '%'; }) });
})()
