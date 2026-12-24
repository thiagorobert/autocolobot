// "Auto" through the game's own menus (round 33): mission 1.1 is started from the level list and won by Auto; the
// profile's missions file must keep the level as not passed, the list must offer mission 1.2 all the same (watched),
// and after a reload of the page too. playdrive.mjs --res 1280x720 (no --scene).
import { ui } from '../playui.mjs';
const GAM = `(function () { const out = {}; const d = '/save/savegame/Player'; try { for (const n of Module.FS.readdir(d)) if (/\\.gam$/.test(n)) out[n] = Module.FS.readFile(d + '/' + n, { encoding: 'utf8' }); } catch (e) { out.error = String(e); } return JSON.stringify(out); })()`;
const LEVEL = `Module.ccall('acweb_level', 'string', [], [])`;
export default async function (h) {
  const u = ui(h), out = {};
  const toList = async () => { await h.sleep(3000); await u.tap(/^OK$/); await h.sleep(1500); await u.tap(/^Missions/); await h.sleep(2000); };
  const waitLevel = async (s) => { for (let i = 0; i < s; i++) { await h.sleep(1000); if (await h.ev('!!Module._acweb_playing()')) return true; } return false; };
  const rows = async () => (await u.dump()).filter((c) => /List/.test(c.cls)).map((c) => c.name.slice(0, 120));
  await toList();
  out.list0 = await rows();
  await h.shot('01-list');
  await u.tap(/^Play/);
  out.loaded1 = await waitLevel(60);
  await h.sleep(2000);
  out.level1 = await h.ev(LEVEL);
  out.gam0 = JSON.parse(await h.ev(GAM));
  await h.page.mouse.click(...Object.values(await h.ev(`(function () { const r = document.getElementById('auto').getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; })()`)));
  for (let i = 0; i < 90 && !(await h.ev('acweb.autoPlay.wins')); i++) await h.sleep(1000);
  out.wins = await h.ev('acweb.autoPlay.wins');
  await h.sleep(6000);
  await h.shot('02-won');
  out.winButtons = (await u.dump()).filter((c) => /Button/.test(c.cls) && c.w > 0).map((c) => [c.id, c.name]);
  const ok = (await u.dump()).find((c) => /Button/.test(c.cls) && c.w > 0);
  if (ok) await u.tapC(ok);
  await h.sleep(4000);
  out.list1 = await rows();
  out.gam1 = JSON.parse(await h.ev(GAM));
  await h.shot('03-list-after');
  await u.tap(/^Play/);
  out.loaded2 = await waitLevel(60);
  await h.sleep(1500);
  out.level2 = await h.ev(LEVEL);
  out.auto2 = await h.ev('acweb.autoPlay.shown');
  await h.shot('04-next');
  // a new visit: the page hands the engine its list of watched levels
  await h.page.reload();
  await h.page.waitForFunction('window.acweb && acweb.state === "running" && !document.getElementById("loading").classList.contains("shown")', null, { timeout: 120000 });
  await toList();
  out.list2 = await rows();
  await h.shot('05-list-reload');
  await u.tap(/^Play/);
  out.loaded3 = await waitLevel(60);
  await h.sleep(1500);
  out.level3 = await h.ev(LEVEL);
  out.watched = await h.ev('localStorage.getItem("acweb.autoWatched")');
  return out;
}
