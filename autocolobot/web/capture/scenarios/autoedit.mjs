// "Auto" (int17): the program Auto handed a unit is the selected one in the unit's program list, so one click on the
// edit button shows the program that runs (read-only); closing the editor goes on playing.
// playdrive.mjs --scene <level> [--mobile 915x412@2.625]; AUTOEDIT_AT = real s after the press (default 25),
// AUTOEDIT_UNITS = how many times "next unit" is pressed (default 4), AUTOEDIT_ROW=1: also click the list's first
// row (the player's own program, if any) and then Auto's row, and open each.
import { ui } from '../playui.mjs';
const AT = Number(process.env.AUTOEDIT_AT || 25), UNITS = Number(process.env.AUTOEDIT_UNITS || 4), ROW = process.env.AUTOEDIT_ROW === '1';
const EDIT = 1312, LIST = 1310, OK = 2000, CANCEL = 2001;
const SEL = `(function () { Module._acweb_objects(); const o = (Module.acwebObjects || []).find(function (o) { return o.sel || o.selected; }); return JSON.stringify(o || null); })()`;
export default async function (h) {
  const u = ui(h), out = { units: [] };
  const t = async () => +(await h.ev('Module._acweb_gametime()')).toFixed(1);
  const press = async () => {
    const id = (await h.ev('document.body.classList.contains("touch")')) ? 'tAuto' : 'auto';
    const r = JSON.parse(await h.ev(`JSON.stringify(document.getElementById('${id}').getBoundingClientRect())`));
    const p = { x: r.x + r.width / 2, y: r.y + r.height / 2 };
    if (id === 'tAuto') { await h.touch('touchStart', [p]); await h.sleep(60); await h.touch('touchEnd', []); } else await h.page.mouse.click(p.x, p.y);
  };
  const open = async (tag) => {
    const d = await u.dump(), e = d.find((c) => c.id === EDIT && c.w > 0);
    const r = { tag, edit: !!e, editOn: !!(e && e.on), list: !!d.find((c) => c.id === LIST && c.w > 0) };
    if (!e || !e.on) return r;
    r.t0 = await t();
    await u.tapC(e); await h.sleep(2500);
    const d2 = await u.dump();
    r.studio = !!d2.find((c) => c.id === OK || c.id === CANCEL);
    r.studioButtons = d2.filter((c) => c.id >= 2000 && c.id < 2100 && c.w > 0).map((c) => c.id + (c.on ? '' : '(off)')).join(' ');
    await h.shot(tag + '-editor');
    const c = d2.find((c) => c.id === CANCEL && c.w > 0) || d2.find((c) => c.id === OK && c.w > 0);
    if (c) { await u.tapC(c); await h.sleep(1500); }
    r.closed = !(await u.dump()).find((c) => c.id === OK || c.id === CANCEL);
    r.t1 = await t(); await h.sleep(3000); r.t2 = await t();
    r.playsOn = r.t2 > r.t1 + 1;
    r.auto = JSON.parse(await h.ev('JSON.stringify({ on: acweb.autoPlay.on, level: acweb.autoPlay.level })'));
    return r;
  };
  await h.sleep(2500);
  await press();
  await h.sleep(AT * 1000);
  out.t = await t();
  await h.shot('00-driving');
  for (let k = 0; k < UNITS; k++) {
    if (await h.ev('!!(acweb.pad && document.body.classList.contains("touch"))')) { await h.ev('acweb.pad.key("Tab", true)'); await h.sleep(120); await h.ev('acweb.pad.key("Tab", false)'); }
    else { await h.ev('document.getElementById("canvas").focus()'); await h.page.keyboard.press('Tab'); }
    await h.sleep(1200);
    const tag = 'u' + k;
    await h.shot(tag + '-selected');
    const r = await open(tag);
    if (ROW && r.list) {
      const l = (await u.dump()).find((c) => c.id === LIST && c.w > 0);
      const rows = Number(process.env.AUTOEDIT_ROWS || 10), n = Number(process.env.AUTOEDIT_AUTOROW || 2);
      await h.tap(l.x + l.w * 0.4, l.y + l.h * (0.5 / rows)); await h.sleep(800);
      r.first = await open(tag + '-row0');
      const l2 = (await u.dump()).find((c) => c.id === LIST && c.w > 0);
      await h.tap(l2.x + l2.w * 0.4, l2.y + l2.h * ((n + 0.5) / rows)); await h.sleep(800);
      r.autoRow = await open(tag + '-rowAuto');
    }
    out.units.push(r);
    h.log(JSON.stringify(r));
  }
  return out;
}
