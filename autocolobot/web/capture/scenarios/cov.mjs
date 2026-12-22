// int10: e1 with what the ladder sees at each screen (acweb.uiCovers, the rung, its log)
// an exercise under a finger (headless): the HUD's sizes, a tooltip while a finger rests, the SatCom, the editor
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = {}; out.lad = {};
  const lad = async (k) => { out.lad[k] = await h.ev("JSON.stringify({ cov: acweb.uiCovers(), playing: Module._acweb_playing(), rung: acweb.rung, size: acweb.size, steps: acweb.autoQuality.map(function (q) { return q.t + ' s ' + q.step.slice(0, 44); }) })"); h.log('ladder', k, out.lad[k]); };
  const all = async () => (await u.dump()).map((c) => c.id + ' ' + c.cls + ' "' + c.name.slice(0, 22) + '"');
  const b = await h.box(), px = (c, fx, fy) => ({ x: b.x + (c.x + c.w * (fx || 0.5)) * b.width, y: b.y + (c.y + c.h * (fy || 0.5)) * b.height });
  const objs = () => h.ev('(Module._acweb_objects(), JSON.stringify(Module.acwebObjects.map(o => [o.id, o.type, Math.round(o.x * 10) / 10, Math.round(o.z * 10) / 10])))');
  await h.sleep(5000); await h.shot('01-level'); await lad('level'); out.hud0 = await u.sizes();
  // a finger rests on the bot's shortcut: its tooltip, no click; lifted: the tooltip goes, nothing selected
  const sc = (await u.dump()).filter((c) => c.cls === 'Shortcut' && c.name);
  const bot = sc[sc.length - 1];
  const before = await all();
  await h.touch('touchStart', [px(bot)]); await h.sleep(1000); await h.shot('02-rest-tooltip'); await lad('tooltip');
  out.rest = { tip: await h.ev('acweb.touch.tip'), added: (await all()).filter((l) => !before.includes(l)) };
  await h.touch('touchEnd', []); await h.sleep(800); await h.shot('03-lifted');
  out.lifted = { tip: await h.ev('acweb.touch.tip'), added: (await all()).filter((l) => !before.includes(l)) };
  // a tap: selected; a second later no tooltip stays
  await u.tapC(bot); await h.sleep(1500); await h.shot('04-tapped'); await lad('selected'); out.hud1 = await u.sizes();
  out.tapped = (await all()).filter((l) => /^200 /.test(l) || /^90 /.test(l));
  // the SatCom: text, a drag scrolls, the programming help and a link in it
  await u.tap(/^Instructions/); await h.sleep(2500); await h.shot('05-satcom'); await h.sleep(6000); await lad('satcom'); out.satcom = await u.sizes();
  await h.drag(0.5, 0.7, 0.5, 0.3, 500); await h.sleep(800); await h.shot('06-satcom-scrolled');
  await u.tap(/^Programming help/); await h.sleep(1500); await h.shot('07-satcom-help');
  if (process.env.LINK) { const [fx, fy] = process.env.LINK.split(',').map(Number); await h.tap(fx, fy); await h.sleep(1500); await h.shot('08-satcom-link'); }
  await u.tap(/^SatCom on standby/); await h.sleep(1500);
  // the editor: new program, type, compile, run
  out.objs0 = await objs();
  await u.tap(/^Add new program/); await h.sleep(2000); await h.shot('09-editor'); await h.sleep(6000); await lad('editor'); out.editor = await u.sizes();
  const ed = (await u.dump()).find((c) => c.cls === 'Edit' && c.h > 0.3);
  await u.tapC(ed, 0.4, 0.17); await h.sleep(800);
  await h.ime('move(5);\n'); await h.ime('fire(1);'); await h.sleep(1200); await h.shot('10-typed'); await h.sleep(6000); await lad('typed');
  out.kbd = await h.ev('JSON.stringify([acweb.touch.kbd, acweb.textInput])');
  const close = await h.ev('(function () { const b = document.getElementById("kbdBar").lastChild.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()');
  await h.page.touchscreen.tap(close.x, close.y); await h.sleep(1000); out.kbd2 = await h.ev('JSON.stringify([acweb.touch.kbd, acweb.textInput])');
  await u.tap(/^Compile/); await h.sleep(1500); await h.shot('11-compiled'); await lad('compiled');
  await u.tap(/^OK/); await h.sleep(1500); await h.shot('12-ok'); await lad('editor closed');
  await u.tap(/^Execute the selected/); await h.sleep(6000); await h.shot('13-ran'); await lad('ran'); out.objs2 = await objs();
  // the game's menu over the level (Escape), and back
  const esc = 'window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))';
  await h.ev(esc); await h.sleep(6000); await h.shot('14-menu'); await lad('menu');
  await h.ev(esc); await h.sleep(5000); await h.shot('15-back'); await lad('back');
  return out;
}
