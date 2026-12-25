// "Auto" and the watchdog (round 45): when none of the player's units has moved for acweb.autoPlay.quietAfter
// game-seconds while Auto drives, the page's line says so and offers "Try again"; Auto is not stopped.
// playdrive.mjs --scene <level>; AUTO_QUIET=never (default): press Auto, wait for the win (AUTO_WAIT real s), the line
// must never show; AUTO_QUIET=stuck: Auto gets the program in the file AUTO_SPEC (one that comes to a stop), the line
// must show with Auto still on, and "Try again" must restart the level with the line gone.
import fs from 'node:fs';
const MODE = process.env.AUTO_QUIET || 'never', WAIT = Number(process.env.AUTO_WAIT || 900);
const ST = `JSON.stringify({ on: acweb.autoPlay.on, stuck: acweb.autoPlay.stuck, quiet: acweb.autoPlay.quiet, gave: acweb.autoPlay.gave, wins: acweb.autoPlay.wins,
  level: acweb.autoPlay.level, quietFor: Math.round(acweb.autoPlay.quietFor || 0), after: acweb.autoPlay.quietAfter, t: +Module._acweb_gametime().toFixed(1),
  shown: document.getElementById('autoStuck').classList.contains('shown'), text: document.getElementById('autoStuck').textContent })`;
export default async function (h) {
  const out = { mode: MODE, longest: 0, shownAt: null };
  const st = async () => JSON.parse(await h.ev(ST));
  await h.sleep(2500);
  for (let i = 0; i < 80 && !(await st()).level; i++) await h.sleep(500);
  const level = (await st()).level;
  if (MODE === 'stuck') {
    const spec = fs.readFileSync(process.env.AUTO_SPEC, 'utf8');
    out.started = await h.ev(`Module.ccall('acweb_auto', 'number', ['string'], [${JSON.stringify(spec)}])`);   // (as the page's button does, with this program)
  } else {
    out.started = await h.ev(`acweb.autoPlay.press()`);
  }
  await h.sleep(1500);
  out.first = await st();
  await h.shot('01-driving');
  const t0 = Date.now();
  let s = out.first;
  while (Date.now() - t0 < WAIT * 1000) {
    await h.sleep(1000);
    s = await st();
    if (s.quietFor > out.longest) out.longest = s.quietFor;
    if (s.shown && out.shownAt === null) { out.shownAt = s.t; out.shown = s; await h.shot('02-line'); if (MODE === 'stuck') break; }
    if (s.wins >= 1 || !s.level) break;
  }
  out.last = s;
  if (MODE === 'never') { await h.shot('03-end'); out.ok = s.wins >= 1 && out.shownAt === null; return out; }
  if (out.shownAt === null) { out.ok = false; return out; }
  await h.sleep(3000);
  out.stays = await st();                     // Auto drives on under the line
  const r = JSON.parse(await h.ev(`JSON.stringify(document.querySelector('#autoStuck button').getBoundingClientRect())`));
  await h.page.mouse.click(r.x + r.width / 2, r.y + r.height / 2);
  for (let i = 0; i < 40; i++) { await h.sleep(500); out.again = await st(); if (out.again.on && out.again.t < 8 && !out.again.shown) break; }
  await h.shot('03-again');
  out.ok = !!(out.shown.on && out.shown.quiet && /Nothing has moved/.test(out.shown.text) && out.stays.on && out.stays.shown && out.again.on && !out.again.shown && out.again.t < 8);
  return out;
}
