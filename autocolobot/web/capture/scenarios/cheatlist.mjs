// The console's "list" (int17): every cheat code on the screen, scrollable; Esc closes it; a click on a line puts its
// code into the console. playdrive.mjs [--scene <level>] [--mobile 915x412@2.625]; without --scene: in the main menu.
import { ui } from '../playui.mjs';
const LIST = 802, CLOSE = 803, CMD = 800;
export default async function (h) {
  const u = ui(h), out = {};
  const has = async (id) => !!(await u.dump()).find((c) => c.id === id && c.w > 0);
  const t = async () => +(await h.ev('Module._acweb_gametime()')).toFixed(1);
  const key = async (k) => { await h.page.keyboard.press(k); await h.sleep(250); };
  const openList = async () => { await key('Backquote'); await h.sleep(400); await h.page.keyboard.type('list', { delay: 60 }); await key('Enter'); await h.sleep(900); };
  await h.sleep(Number(process.env.CHEAT_AT || 6) * 1000);
  await h.ev('document.getElementById("canvas").focus()');
  out.playing = await h.ev('Module._acweb_playing()');
  if (!out.playing) { await key('Enter'); await h.sleep(2500); }      // (a new profile: the player's name screen first; the console does not open there)
  await openList();
  out.open = await has(LIST); out.closeButton = await has(CLOSE);
  const l = (await u.dump()).find((c) => c.id === LIST);
  const css = await u.css();
  out.listPx = l && [Math.round(l.w * css.w), Math.round(l.h * css.h)];
  await h.shot('01-top');
  out.t0 = await t(); await h.sleep(2500); out.t1 = await t(); out.paused = out.t1 === out.t0;
  for (let i = 0; i < 5; i++) await h.page.mouse.wheel(0, 300), await h.sleep(150);
  await h.page.mouse.move(css.w / 2, css.h / 2);
  for (let i = 0; i < 6; i++) await h.page.mouse.wheel(0, 300), await h.sleep(150);
  await h.shot('02-wheel');
  await key('End'); await h.sleep(500);
  await h.shot('03-end');
  if (!out.open) return out;
  await key('Escape'); await h.sleep(600);
  out.closedByEsc = !(await has(LIST));
  out.t2 = await t(); await h.sleep(2500); out.t3 = await t(); out.playsOn = !out.playing || out.t3 > out.t2;
  // the next backtick opens the console as usual
  await key('Backquote'); await h.sleep(500);
  out.consoleAfter = await has(CMD);
  await h.shot('04-console');
  await key('Enter'); await h.sleep(400);
  // a click on a line: its code in the console ("fullpower" is the 9th row: a heading, 6 codes, a heading, then it)
  await openList();
  const l2 = (await u.dump()).find((c) => c.id === LIST);
  const rows = Number(process.env.CHEAT_ROWS || 0);
  if (l2 && rows) {
    await h.tap(l2.x + l2.w * 0.3, l2.y + l2.h * (9.5 / rows)); await h.sleep(800);
    out.clickClosed = !(await has(LIST)); out.clickConsole = await has(CMD);
    await h.shot('05-clicked');
    await key('Escape'); await key('Enter'); await h.sleep(300);
  } else { await key('Backquote'); await h.sleep(500); out.closedByConsoleKey = !(await has(LIST)); }
  out.endOpen = await has(LIST);
  return out;
}
