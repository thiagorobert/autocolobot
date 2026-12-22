// A desktop with mouse and keyboard, by the controls' names: nothing of the touch layer; select the bot, new program,
// type, compile. (playdrive.mjs --scene exercises101 --res 1280x720, no --mobile.)
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h);
  await h.sleep(5000);
  const out = { touch: await h.ev('JSON.stringify([acweb.touch || null, document.body.className].concat(["bar", "tbar", "pad"].map(function (i) { const e = document.getElementById(i); return e ? getComputedStyle(e).display : "-"; })))') };
  await h.shot('01-level');
  const sc = (await u.dump()).filter((c) => c.cls === 'Shortcut' && c.name);
  out.bot = sc.length ? sc[sc.length - 1].name : null;
  await u.tapC(sc[sc.length - 1]); await h.sleep(1200);
  out.add = await u.tap(/^Add new program/); await h.sleep(1500); await h.shot('02-editor');
  const ed = (await u.dump()).find((c) => c.cls === 'Edit' && c.h > 0.3);
  out.editor = !!ed;
  // (the click lands where the scenario's first version clicked, 0.5 / 0.45 of the picture: the stored pictures of
  // r6phone's desktop runs stay comparable, caret and all)
  await u.tapC(ed, (0.5 - ed.x) / ed.w, (0.45 - ed.y) / ed.h); await h.sleep(500);
  await h.type('move(5);'); await h.key('Enter'); await h.type('fire(1);'); await h.sleep(800); await h.shot('03-typed');
  out.after = await h.ev('JSON.stringify([document.activeElement && document.activeElement.id, acweb.textInput])');
  out.compiled = await u.tap(/^Compile/); await h.sleep(1200); await h.shot('04-compiled');
  return out;
}
