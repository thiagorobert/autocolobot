// The Moto, the menu walk by the buttons' names: start -> (name) -> main menu -> missions -> a level -> the page's
// menu -> game menu -> save -> load; options on the way. Sizes in CSS px at every screen.
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = {};
  const step = async (k, ms, screen) => { await h.sleep(ms || 2500); await h.shot(k); if (screen) await h.screen(k + '-screen'); out[k] = await u.sizes(); h.log(k, JSON.stringify(out[k]).slice(0, 900)); };
  const center = (id) => h.ev('(function () { const r = document.getElementById("' + id + '").getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2, w: r.width }; })()');
  const pageMenu = async (id) => { let c = await center('tMenu'); await h.tapAt(c.x, c.y); await h.sleep(700); c = await center(id); await h.tapAt(c.x, c.y); };
  await h.sleep(5000); await h.screen('00-upright-screen');
  const fsb = await center('turnFs');
  if (fsb.w > 0) { await h.tapAt(fsb.x, fsb.y); await h.sleep(3500); }
  out.state = await h.ev('JSON.stringify({ t: acweb.touch, fs: !!document.fullscreenElement, inner: [innerWidth, innerHeight], size: acweb.size })');
  await step('01-first', 1000, true);
  if (await u.find(/^Appearance/, /Button/)) { await u.tap(/^OK$/); await step('02-main', 2500, true); } else out['02-main'] = out['01-first'];
  await u.tap(/^Options/); await step('03-options', 2500, true);
  if (await u.stockOptions()) await step('03a-options-stock', 2500, true);
  if (await u.tap(/^Game$/)) await step('03b-options-game', 1500);
  await u.tap(/Back/); await step('04-main', 2500);
  await u.tap(/^Missions/); await step('05-missions', 2500, true);
  await u.tap(/^Play/); await step('06-level', 22000, true);
  await pageMenu('tEsc'); await step('07-pause', 2500, true);
  await u.tap(/^Save/); await step('08-save', 2500, true);
  await u.tap(/^Save/); await step('09-saved', 4000);
  await pageMenu('tEsc'); await step('10-pause-again', 2500);
  await u.tap(/^Load/); await step('11-load', 2500, true);
  { const l = await u.find(/saved/, /List/); if (l) { await u.tapC(l, 0.4, 20 / (l.h * (await u.css()).h)); await h.sleep(800); await h.shot('11b-row'); } }
  await u.tap(/^Load/); await step('12-loaded', 15000, true);
  out.end = await h.ev('JSON.stringify({ state: acweb.state, size: acweb.size, rung: acweb.rung })');
  return out;
}
