// "Auto" on a level that can no longer be won (round 36; exercise 4.3, challenge 2.1): the page's line and its
// "Try again". The crazy bot stops for good only about once in twelve games, so the test shortens the page's wait
// (acweb.autoPlay.stuckAfter, game-s; stuckNear: how near the crosses left must be) until the bot's short halt while it lays a cross counts; then the real wait again,
// and Auto must win the restarted level. playdrive.mjs --scene exercises403
const ST = `JSON.stringify({ on: acweb.autoPlay.on, stuck: acweb.autoPlay.stuck, wins: acweb.autoPlay.wins, level: acweb.autoPlay.level, t: +Module._acweb_gametime().toFixed(1),
  shown: document.getElementById('autoStuck').classList.contains('shown'), text: document.getElementById('autoStuck').textContent })`;
export default async function (h) {
  const out = {};
  const st = async () => JSON.parse(await h.ev(ST));
  const click = async (sel) => { const r = JSON.parse(await h.ev(`JSON.stringify(document.querySelector('${sel}').getBoundingClientRect())`)); await h.page.mouse.click(r.x + r.width / 2, r.y + r.height / 2); };
  await h.sleep(2500);
  await h.ev('acweb.autoPlay.stuckAfter = 0.4; acweb.autoPlay.stuckNear = 1000');
  await click(await h.ev('document.body.classList.contains("touch")') ? '#tAuto' : '#auto');
  for (let i = 0; i < 60 && !(await st()).stuck; i++) await h.sleep(500);
  out.stuck = await st();
  await h.shot('01-stuck');
  await h.ev('acweb.autoPlay.stuckAfter = 0; acweb.autoPlay.stuckNear = 0');
  await click('#autoStuck button');
  for (let i = 0; i < 40; i++) { await h.sleep(500); out.again = await st(); if (out.again.on && out.again.t < 8 && !out.again.shown) break; }
  await h.shot('02-again');
  for (let i = 0; i < 300 && (await st()).wins < 1; i++) await h.sleep(1000);
  out.end = await st();
  await h.shot('03-end');
  return out;
}
