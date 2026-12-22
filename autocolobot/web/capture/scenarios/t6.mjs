// the editor under a finger, by the buttons' names (int10's port of r5's t6, which tapped fixed places of r5's HUD):
// new program, type 30 lines (more than the window holds), the picture pans, a drag scrolls, a long press then a drag selects, the row's last key
// closes the keyboard, compile, OK.   playdrive.mjs --mobile 915x412@2.625 --query "scene=exercises101&kbh=200"
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { notFound: [] };
  const st = async (k) => { out[k] = await h.ev('JSON.stringify({ mode: acweb.touch.mode, kbd: acweb.touch.kbd, pan: acweb.touch.pan, ti: acweb.textInput, act: document.activeElement && document.activeElement.id, caretY: Math.round(Module._acweb_caret(1) * 1000) / 1000, caretSeen: !!Module._acweb_caret(3) })'); h.log(k, out[k]); };
  const tap = async (re) => { if (!(await u.tap(re))) out.notFound.push(String(re)); };
  // a place on the picture that is on the screen now: x in parts of the canvas, y in CSS px from the screen's top
  // (the picture is panned up while the keyboard is open)
  const at = async (fx, yPx) => { const b = await h.box(); return { fx: fx, fy: (yPx - b.y) / b.height, x: b.x + fx * b.width, y: yPx }; };
  await h.sleep(4000);
  const sc = (await u.dump()).filter((c) => c.cls === 'Shortcut' && c.name);
  await u.tapC(sc[sc.length - 1]); await h.sleep(1200); await h.shot('01-bot');
  await tap(/^Add new program/); await h.sleep(2000); await h.shot('02-editor'); await st('editor');
  const ed = (await u.dump()).find((c) => c.cls === 'Edit' && c.h > 0.3);
  out.edit = !!ed;
  await u.tapC(ed, 0.4, 0.17); await h.sleep(900); await h.shot('03-keyboard'); await st('keyboard');
  for (let i = 0; i < 30; i++) await h.ime('move(' + i + ');\n');
  await h.sleep(1200); await st('typed'); await h.shot('04-typed-pan');
  // scroll (judged from pictures 04 and 05: the text's last lines move down by the drag): the finger moves down inside the text that is visible above the keyboard and its row of keys
  const a = await at(0.4, 50), b = await at(0.4, 150);
  await h.drag(a.fx, a.fy, b.fx, b.fy, 600); await h.sleep(700); await st('scrolled'); await h.shot('05-scrolled');
  // long press, then drag: select
  const p = await at(0.12, 90);
  await h.touch('touchStart', [{ x: p.x, y: p.y }]); await h.sleep(700); out.modeLong = await h.ev('acweb.touch.mode');
  const box = await h.box();
  for (let i = 1; i <= 8; i++) { await h.touch('touchMove', [{ x: p.x + 0.02 * i * box.width, y: p.y + 3 * i }]); await h.sleep(30); }
  await h.touch('touchEnd', []); await h.sleep(500); await h.shot('06-selected'); await st('selected');
  // the row's last key closes the keyboard
  const close = await h.ev('(function () { const b = document.getElementById("kbdBar").lastChild.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()');
  await h.page.touchscreen.tap(close.x, close.y); await h.sleep(900); await st('closed'); await h.shot('07-closed');
  await tap(/^Compile/); await h.sleep(1300); await h.shot('08-compiled');
  out.compiled = (await u.dump()).filter((c) => /Compilation|error/i.test(c.name)).map((c) => c.name);
  await tap(/^OK/); await h.sleep(1300); await h.shot('09-ok');
  out.editorGone = !(await u.find(/^Compile/));
  return out;
}
