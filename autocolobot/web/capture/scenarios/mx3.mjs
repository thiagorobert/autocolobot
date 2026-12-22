// int10: mx with what the ladder sees at each screen (acweb.uiCovers, the rung, its log)
// The Moto, an exercise by the buttons' names: upright -> "play sideways" -> a finger rests on the bot (tooltip, no
// click) -> tap it -> SatCom (read, scroll, close) -> new program -> keyboard -> type -> compile -> run
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = {};
  const st = async (k) => { out[k] = await h.ev('JSON.stringify({ t: acweb.touch, ti: acweb.textInput, fs: !!document.fullscreenElement, inner: [innerWidth, innerHeight], vv: [Math.round(visualViewport.height), Math.round(visualViewport.offsetTop)], ori: screen.orientation && screen.orientation.type, size: acweb.size, rung: acweb.rung, cov: acweb.uiCovers(), playing: Module._acweb_playing(), steps: acweb.autoQuality.map(function (q) { return q.t + " s " + q.step.slice(0, 44); }) })'); h.log(k, out[k]); };
  const center = (id) => h.ev('(function () { const e = document.getElementById("' + id + '"); const r = (e.id === "kbdBar" ? e.lastChild : e).getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2, w: r.width }; })()');
  const box = () => h.ev('(function () { const r = document.getElementById("canvas").getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height }; })()');
  const objs = () => h.ev('(Module._acweb_objects(), JSON.stringify(Module.acwebObjects.map(o => [o.id, o.type, Math.round(o.x * 10) / 10, Math.round(o.z * 10) / 10])))');
  const names = async () => (await u.dump()).map((c) => c.id + ' ' + c.cls + ' "' + c.name.slice(0, 22) + '"');
  await h.sleep(4000);
  await st('upright'); await h.shot('01-upright'); await h.screen('01-upright-screen');
  const fsb = await center('turnFs');
  if (fsb.w > 0) { await h.tapAt(fsb.x, fsb.y); await h.sleep(3500); }
  await st('sideways'); await h.shot('02-sideways'); await h.screen('02-sideways-screen'); out.hud0 = await u.sizes();
  // a finger rests on the bot's shortcut
  const sc = (await u.dump()).filter((c) => c.cls === 'Shortcut' && c.name), bot = sc[sc.length - 1], b = await box();
  const before = await names();
  await h.touch('touchStart', [{ x: b.x + (bot.x + bot.w / 2) * b.w, y: b.y + (bot.y + bot.h / 2) * b.h }]); await h.sleep(1100); await h.shot('03-rest-tooltip');
  out.rest = { tip: await h.ev('acweb.touch.tip'), added: (await names()).filter((l) => !before.includes(l)) };
  await h.touch('touchEnd', []); await h.sleep(900); await h.shot('04-lifted');
  out.lifted = { tip: await h.ev('acweb.touch.tip'), added: (await names()).filter((l) => !before.includes(l)) };
  await u.tapC(bot); await h.sleep(1500); await h.shot('05-bot'); await h.sleep(3000); await st('selected'); out.hud1 = await u.sizes();
  out.afterTap = (await names()).filter((l) => /^200 /.test(l));
  if (process.env.STEP === '1') return out;
  // the SatCom
  await u.tap(/^Instructions/); await h.sleep(3000); await h.shot('06-satcom'); await h.sleep(8000); await st('satcom'); out.satcom = await u.sizes();
  await h.drag(0.5, 0.75, 0.5, 0.3, 600); await h.sleep(1000); await h.shot('07-satcom-scrolled');
  await u.tap(/^Programming help/); await h.sleep(2000); await h.shot('08-satcom-help');
  await u.tap(/^SatCom on standby/); await h.sleep(1500);
  // the editor
  out.objs0 = await objs();
  await u.tap(/^Add new program/); await h.sleep(2500); await h.shot('09-editor'); await h.sleep(8000); await st('editor'); out.editor = await u.sizes();
  const ed = (await u.dump()).find((c) => c.cls === 'Edit' && c.h > 0.3);
  await u.tapC(ed, 0.4, 0.17); await h.sleep(2500); await st('keyboard'); await h.shot('10-keyboard'); await h.screen('10-keyboard-screen');
  await h.text('move(5);'); await h.sleep(500);
  await h.keyevent('KEYCODE_ENTER'); await h.sleep(500);
  await h.text('fire(1);'); await h.sleep(1500);
  await h.shot('11-typed'); await h.screen('11-typed-screen'); await h.sleep(6000); await st('typed');
  const close = await center('kbdBar');
  await h.tapAt(close.x, close.y); await h.sleep(1500); await st('closed'); await h.shot('12-closed');
  await u.tap(/^Compile/); await h.sleep(1500); await h.shot('13-compiled'); await st('compiled');
  out.compiled = (await u.dump()).filter((c) => /Compilation|error/i.test(c.name)).map((c) => c.name);
  await u.tap(/^OK/); await h.sleep(1500); await h.shot('14-ok'); await st('editor closed');
  out.objs1 = await objs();
  await u.tap(/^Execute the selected/); await h.sleep(800); await h.shot('15-run'); await h.screen('15-run-screen');
  await h.sleep(5500); await h.shot('16-ran'); out.objs2 = await objs(); await h.sleep(8000); await st('end');
  return out;
}
