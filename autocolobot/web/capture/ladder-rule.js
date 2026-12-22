// ladder-rule.js: the quality ladder's rule for a slow page, with made-up readings (acweb.ladderFeed(ms, now, cpu)).
//   capture.mjs --site <battle|duel|play site> --out <dir> --no-shots --query auto=1 --eval capture/ladder-rule.js
// Prints JSON: { mode, ok, checks: [[name, pass, detail]...], steps }. Needs the ladder on: auto=1 (capture.mjs fixes the picture's size, which switches it off) or quality=phone.
// The rule: a slow reading with over 70 % of it inside the page is the game's own work, not the picture's.
//   battle: nothing moves. duel, game: down to the next rung that changes more than the resolution, resolution kept.
// A slow reading spent outside the page (the GPU) goes down the rungs as before, resolution and all.
(function () {
  const checks = [], mode = acweb.mode, battle = mode !== 'duel' && mode !== 'play';
  const ck = function (name, pass, detail) { checks.push([name, !!pass, detail]); };
  if (!acweb.ladderFeed) return JSON.stringify({ mode: mode, ok: false, checks: [['the ladder runs (quality auto)', false, { auto: acweb.auto }]] });
  let now = 1000;
  const feed = function (n, ms, cpu) { for (let k = 0; k < n; k++) { acweb.ladderFeed(ms, now, cpu); now += 1000; } return { rung: acweb.rung, scale: acweb.scale }; };
  feed(8, 16, 4);                                   // past the readings that are not read after the start
  const a = { rung: acweb.rung, scale: acweb.scale };
  // 1. slow, 36 of 40 ms inside the page, for 12 s
  const b = feed(12, 40, 36);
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
  const d = feed(12, 40, 5);
  ck(mode + ', slow outside the page: the rung goes down', d.rung > c.rung, { from: c, to: d });
  ck(mode + ': and the resolution with it', d.scale < c.scale, { from: c, to: d });
  // 4. a reading without the page's share (the old tests' feed) counts as the picture's
  const e0 = { rung: acweb.rung, scale: acweb.scale };
  feed(40, 12); const e1 = feed(1, 12); const e = feed(4, 60);
  ck(mode + ', no page share given: down as before', e.rung > e1.rung, { before: e0, up: e1, to: e });
  return JSON.stringify({ mode: mode, ok: checks.every(function (x) { return x[1]; }), checks: checks,
                          steps: acweb.autoQuality.map(function (q) { return q.step.slice(0, 40) + ' [' + (q.why || '') + '] ' + Math.round(q.scale * 100) + '%'; }) });
})()
