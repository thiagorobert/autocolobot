// the menu walk under a finger: name -> main menu -> missions -> a level -> pause -> save -> load; settings; sizes on the way
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = {};
  const step = async (k, ms) => { await h.sleep(ms || 2000); await h.shot(k); out[k] = await u.sizes(); h.log(k, JSON.stringify(out[k])); };
  await h.sleep(4000); await step('01-name', 1000);
  await u.tap(/^OK$/); await step('02-main');
  await u.tap(/^Options/); await step('03-options');
  if (await u.stockOptions()) await step('03a-options-stock');
  for (const [i, t] of [/^Graphics/, /^Game/, /^Controls/, /^Sound/].entries()) { if (await u.tap(t)) await step('03' + 'bcde'[i] + '-options', 1200); }
  await u.tap(/Back|^OK$|Done/); await step('04-main-again');
  await u.tap(/^Missions/); await step('05-missions');
  await u.tap(/^Play/); await step('06-level', 14000);
  out.objs = await h.ev('(Module._acweb_objects(), JSON.stringify(Module.acwebObjects.slice(0, 6).map(o => [o.id, o.type])))');
  await h.ev('window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))');
  await step('07-pause');
  await u.tap(/^Save/); await step('08-save');
  await u.tap(/^Save/); await step('09-saved', 3000);
  await h.ev('window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))');
  await step('10-pause-again');
  await u.tap(/^Load/); await step('11-load');
  { const l = await u.find(/saved/, /List/); if (l) { await u.tapC(l, 0.4, 20 / (l.h * (await u.css()).h)); await h.sleep(800); await h.shot('11b-row'); } }
  await u.tap(/^Load/); await step('12-loaded', 12000);
  return out;
}
