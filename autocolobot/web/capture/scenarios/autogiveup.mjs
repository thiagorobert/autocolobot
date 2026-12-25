// "Auto" when a program says it cannot go on (round 45): message("Auto gives up: <why>") stops Auto, the page's line
// says why and offers "Try again", which restarts the level and starts Auto again with the level's real program.
// The test hands the astronaut a program that gives up after two seconds. playdrive.mjs --scene missions101
const ST = `JSON.stringify({ on: acweb.autoPlay.on, stuck: acweb.autoPlay.stuck, gave: acweb.autoPlay.gave, wins: acweb.autoPlay.wins, level: acweb.autoPlay.level,
  t: +Module._acweb_gametime().toFixed(1), shown: document.getElementById('autoStuck').classList.contains('shown'), text: document.getElementById('autoStuck').textContent })`;
const SPEC = '@unit Me 1\nextern void object::Auto()\n{\n\twait(2);\n\tmessage("Auto gives up: this is a test, nothing is wrong.");\n\twhile (true) wait(1);\n}\n';
export default async function (h) {
  const out = {};
  const st = async () => JSON.parse(await h.ev(ST));
  const click = async (sel) => { const r = JSON.parse(await h.ev(`JSON.stringify(document.querySelector('${sel}').getBoundingClientRect())`)); await h.page.mouse.click(r.x + r.width / 2, r.y + r.height / 2); };
  await h.sleep(2500);
  for (let i = 0; i < 80 && !(await st()).level; i++) await h.sleep(500);
  out.started = await h.ev(`Module.ccall('acweb_auto', 'number', ['string'], [${JSON.stringify(SPEC)}])`);
  for (let i = 0; i < 60 && !(await st()).stuck; i++) await h.sleep(500);
  out.gaveUp = await st();
  await h.shot('01-gave-up');
  await h.sleep(4000);
  out.stays = await st();                     // the line stays while the level does
  await click('#autoStuck button');
  for (let i = 0; i < 40; i++) { await h.sleep(500); out.again = await st(); if (out.again.on && out.again.t < 8 && !out.again.shown) break; }
  await h.shot('02-again');
  for (let i = 0; i < 120 && (await st()).wins < 1; i++) await h.sleep(1000);
  out.end = await st();
  await h.shot('03-end');
  out.ok = !!(out.gaveUp.shown && !out.gaveUp.on && /given up: this is a test/.test(out.gaveUp.text) && out.stays.shown && out.again.on && !out.again.shown && out.end.wins === 1);
  return out;
}
