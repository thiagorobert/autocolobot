// autocolobot live: the schedule, a pure function of UTC time and the match table (schedule.json, made by
// make_schedule.py). No state, no clock of its own, no network: every visitor who asks with the same time gets the
// same match at the same point. Used by the page (live.html) and, under Node, by the tests (capture/livetest.mjs).
//
// The table's matches repeat as a cycle from table.epoch. A match's slot is
//   pre s ("up next": the pick, the countdown) + its play time + post s (the result on the battlefield),
// and its play time is known in advance: a duel is the same game for a seed on every machine, the table holds the
// game time of its end, and the channel plays at table.speed game-s per second:
//   play = ceil((end + tail) / speed) s.
// Matches are numbered from 1 (the first slot after the epoch) for good: n = cycle number x matches + place + 1.
//
//   const s = LiveSchedule.create(table);
//   s.at(ms)        -> { match, phase: 'pre' | 'play' | 'post', gameT, toStart, toEnd, toNext }   (ms = UTC, Date.now())
//   s.match(n)      -> { n, index, game, slot, start, end, next, playMs }                         (times in UTC ms)
//   s.featured(ms)  -> the day's featured match: the first one worth it that starts at or after 12:00 UTC of ms's day
//   s.day(ms)       -> 'YYYY-MM-DD' (UTC)
(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else root.LiveSchedule = factory();
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';
  const DAY = 86400000;

  function create(table) {
    const epoch = Date.parse(table.epoch);
    const games = table.matches;
    const N = games.length;
    if (!N || !Number.isFinite(epoch)) throw new Error('live schedule: an empty table or no epoch');
    const pre = table.pre * 1000, post = table.post * 1000;
    const playMs = games.map(function (g) { return Math.ceil((g.end + table.tail) / table.speed) * 1000; });
    const offs = [];
    let cycle = 0;
    for (let i = 0; i < N; i++) { offs.push(cycle); cycle += pre + playMs[i] + post; }

    function match(n) {
      n = Math.floor(n);
      const k = n - 1, c = Math.floor(k / N), i = k - c * N;
      const slot = epoch + c * cycle + offs[i];
      return { n: n, index: i, game: games[i], slot: slot, start: slot + pre, end: slot + pre + playMs[i],
               next: slot + pre + playMs[i] + post, playMs: playMs[i] };
    }

    function at(ms) {
      const rel = ms - epoch, c = Math.floor(rel / cycle), r = rel - c * cycle;
      let lo = 0, hi = N - 1;                      // the last slot that starts at or before r
      while (lo < hi) {
        const mid = (lo + hi + 1) >> 1;
        if (offs[mid] <= r) lo = mid; else hi = mid - 1;
      }
      const m = match(c * N + lo + 1);
      const phase = ms < m.start ? 'pre' : ms < m.end ? 'play' : 'post';
      return { match: m, phase: phase,
               // the game time on air (0 before the start; the table's end once the match is over)
               gameT: phase === 'pre' ? 0 : Math.min((ms - m.start) / 1000 * table.speed, m.game.end),
               toStart: m.start - ms, toEnd: m.end - ms, toNext: m.next - ms };
    }

    function day(ms) { return new Date(Math.floor(ms / DAY) * DAY).toISOString().slice(0, 10); }

    function featured(ms) {
      const noon = Math.floor(ms / DAY) * DAY + DAY / 2;
      let m = at(noon).match;
      if (m.start < noon) m = match(m.n + 1);
      const first = m;
      for (let i = 0; i < N; i++, m = match(m.n + 1)) if (m.game.feature) return m;
      return first;
    }

    return { table: table, epoch: epoch, cycle: cycle, count: N, speed: table.speed, match: match, at: at,
             featured: featured, day: day };
  }

  return { create: create };
});
