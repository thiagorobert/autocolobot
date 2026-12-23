// a level of any planet under a finger (--scene <level>): a save is made and loaded back, and the short options
// apply there (an exercise, a challenge or a code battle has no saves, as stock: the options only). Checks: the level plays; the pause menu's Save writes a save; Load brings the level back with the
// same objects and the astronaut or first object where it stood; the picture is a level's (not black, not blown
// out); Options in the pause menu opens the page's panel; tooltips and the effects' volume change in
// the engine and in colobot.ini, and are put back as found.
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { checks: [] };
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const esc = () => h.ev('window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))');
  const world = () => h.ev(`(function () { Module._acweb_objects(); const o = Module.acwebObjects || [];
    const me = o.find(function (q) { return q.type === 300; }) || o[0] || {};
    return { n: o.length, types: o.map(function (q) { return q.type; }).sort().join(','), me: [Math.round(me.x), Math.round(me.z)], playing: Module._acweb_playing(), look: acweb.look, rung: acweb.rung }; })()`);
  // the picture's mean brightness, 0..255 (from a screenshot: a WebGL canvas cannot be read back after its frame)
  const mean = async (name) => { await h.shot(name); const b64 = (await h.page.screenshot()).toString('base64');
    return h.page.evaluate(async (data) => { const im = new Image(); im.src = 'data:image/png;base64,' + data; await im.decode();
      const t = document.createElement('canvas'); t.width = 64; t.height = 36; const x = t.getContext('2d'); x.drawImage(im, 0, 0, 64, 36);
      const d = x.getImageData(0, 0, 64, 36).data; let s = 0; for (let i = 0; i < d.length; i += 4) s += d[i] + d[i + 1] + d[i + 2]; return Math.round(s / (d.length / 4 * 3)); }, b64); };
  const state = () => h.ev(`(function () {
    const o = (k) => Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], [k, 0, 0]);
    const ini = Module.FS.readFile('/save/colobot.ini', { encoding: 'utf8' });
    const key = (k) => { const m = new RegExp('^' + k + '=(.*)$', 'm').exec(ini); return m ? m[1] : null; };
    return { open: !!(acweb.options && acweb.options.open), volume: o('volume'), tooltips: o('tooltips'), ini: { AudioVolume: key('AudioVolume'), Tooltips: key('Tooltips') } }; })()`);
  await h.sleep(9000);
  // a challenge opens with its instructions: switched off
  if (await u.find(/^SatCom on standby/)) { await u.tap(/^SatCom on standby/); await h.sleep(1500); }
  const w0 = await world(); out.before = w0;
  const m0 = await mean('01-level');
  ok('the level plays', w0.playing === 1 && w0.n > 0, w0);
  // (a mission's landing film takes the first Escape: it ends the film; the next one opens the menu)
  let tries = 0;
  for (; tries < 4; tries++) { await esc(); await h.sleep(2500); if (await u.find(/^Options/, /Button/)) break; }
  out.escapes = tries + 1;
  ok('Escape opens the pause menu', !!(await u.find(/^Options/, /Button/)), tries + 1);
  const canSave = !!(await u.find(/^Save/, /Button/)) && !!(await u.find(/^Load/, /Button/));
  out.saves = canSave;
  if (!canSave) h.log('no Save / Load in this level\'s pause menu (an exercise, a challenge or a code battle: as stock)');
  if (canSave) {
  const w0b = await world(); w0.n = w0b.n; w0.types = w0b.types; w0.me = w0b.me;      // (as it stands when saved: a film moves things)
  await u.tap(/^Save/); await h.sleep(2000);
  await u.tap(/^Save/); await h.sleep(3500);
  const saves = await h.ev(`(function () { const out = []; (function walk(d) { let l = []; try { l = Module.FS.readdir(d); } catch (e) { return; }
    for (const n of l) { if (n === '.' || n === '..') continue; const p = d + '/' + n; try { if (Module.FS.isDir(Module.FS.stat(p).mode)) walk(p); else if (n === 'data.sav') out.push(p); } catch (e) {} } })('/save'); return out; })()`);
  ok('a save is written', saves.length > 0, saves.slice(0, 3));
  await h.sleep(500);
  if (!(await u.find(/^Load/, /Button/))) { await esc(); await h.sleep(1500); }
  await u.tap(/^Load/); await h.sleep(2000);
  { const l = await u.find(/saved/, /List/); if (l) { await u.tapC(l, 0.4, 20 / (l.h * (await u.css()).h)); await h.sleep(800); } }
  await h.shot('02-load-list');
  // the loaded world is read as soon as it is there (the page counts the loads), not 12 s later: a level whose insects
  // shoot from the first second (Terranova 2: both bots are shot down within 10 s, save or no save) had fewer objects
  // by then, and that read as a save that lost them (Saves 2004; scenarios/sv.mjs compares the two worlds exactly)
  const loads = await h.ev('acweb.levelLoads');
  const t0 = Date.now();
  await u.tap(/^Load/);
  let w1 = null;
  for (let i = 0; i < 48 && !w1; i++) { await h.sleep(250); if (await h.ev('acweb.levelLoads') > loads) w1 = await world(); }
  if (!w1) w1 = await world();
  out.after = w1; out.loadedAfterMs = Date.now() - t0;
  await h.sleep(Math.max(0, 12000 - (Date.now() - t0)));
  const m1 = await mean('03-loaded');
  ok('the save loads: the level plays again', w1.playing === 1, w1.playing);
  ok('the same objects', w1.types === w0.types, [w0.n, w1.n]);
  ok('the astronaut (or the first object) where it stood, within 3 m', Math.hypot(w1.me[0] - w0.me[0], w1.me[1] - w0.me[1]) <= 3, [w0.me, w1.me]);
  ok('the same renderer', w1.look === w0.look, [w0.look, w1.look]);
  ok('the picture is a level\'s (not black, not blown out: mean 20..235; before the save it was ' + m0 + ')', m1 >= 20 && m1 <= 235, m1);
  // the loaded world runs: the Up key walks the astronaut (Tour 1405: the engine stayed paused after a load, nothing moved and
  // no object was drawn)
  const w1b = await world();
  await h.page.keyboard.down('ArrowUp'); await h.sleep(2500); await h.page.keyboard.up('ArrowUp'); await h.sleep(500);
  const w2 = await world(); const walked = Math.hypot(w2.me[0] - w1b.me[0], w2.me[1] - w1b.me[1]);
  ok('the loaded world runs: the Up key moves the astronaut (or the first object) at least 1 m in 2.5 s (a key or a bot stands in its way on a ship\'s pad; 0 = nothing runs, or a bot is the selected object)', walked >= 1, Math.round(walked * 10) / 10);
  await mean('03b-walked');
  }
  // the short options, from the pause menu
  const s0 = await state();
  if (canSave) { for (let i = 0; i < 4; i++) { await esc(); await h.sleep(2500); if (await u.find(/^Options/, /Button/)) break; } }
  await u.tap(/^Options/); await h.sleep(1500);
  const s1 = await state();
  ok('Options in the pause menu opens the short panel', s1.open, s1.open);
  await h.shot('04-panel');
  if (s1.open) {
    await u.tapEl('optTip'); await u.tapEl('optVol', s0.volume > 50 ? 0.3 : 0.8);
    const s2 = await state(); out.changed = s2;
    ok('tooltips and the effects\' volume change, in the engine and in colobot.ini', s2.tooltips === 1 - s0.tooltips && s2.volume !== s0.volume &&
      Number(s2.ini.Tooltips) === s2.tooltips && Number(s2.ini.AudioVolume) === s2.volume, [s0, s2]);
    // put back as found
    await u.tapEl('optTip');
    await h.ev(`Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], ['volume', ${s0.volume}, 1])`);
    const s3 = await state();
    ok('put back as found', s3.tooltips === s0.tooltips && s3.volume === s0.volume, [s3.tooltips, s3.volume]);
    await u.tapEl('optDone'); await h.sleep(800);
    ok('Done: the pause menu is there', !(await state()).open && !!(await u.find(/^Options/, /Button/)), null);
  }
  await esc(); await h.sleep(1200);
  ok('back in the level', (await world()).playing === 1, null);
  out.ok = out.checks.every((c) => c[1]);
  h.log(out.ok ? 'ALL OK' : 'SOME FAILED', out.checks.filter((c) => c[1]).length + ' of ' + out.checks.length);
  return out;
}
