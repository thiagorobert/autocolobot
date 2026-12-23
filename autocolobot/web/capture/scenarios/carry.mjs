// Does a returning player's storage carry over to a newer build? Two runs, one file between them (CARRYFILE):
//   CARRY=save  on the OLDER build's play site (--scene <a mission>): the effects' volume is set to 35 and tooltips
//               flipped through the engine (so colobot.ini is the old build's own), a save is made from the pause menu,
//               then everything under /save (the IndexedDB mount: saves, colobot.ini) and the page's localStorage is
//               written to CARRYFILE with the saved world's summary.
//   CARRY=load  on the NEWER build's play site (same --scene): the files are put back under /save and the localStorage
//               entries set, the page is reloaded (the engine then starts from IndexedDB as a returning player's does),
//               and the checks run: the settings are the old ones, the old save is in the list and loads into the same
//               world, and the loaded world runs.
// The two builds must mount /save the same way (they do since the play page exists); this does not test a change of
// the browser's own IndexedDB format (same Emscripten on both sides).
import fs from 'node:fs';
import { ui } from '../playui.mjs';
export default async function (h) {
  const mode = process.env.CARRY, file = process.env.CARRYFILE;
  if (!/^(save|load)$/.test(mode || '') || !file) throw new Error('carry.mjs: CARRY=save|load and CARRYFILE=<file>');
  const u = ui(h), out = { mode, checks: [] };
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const esc = () => h.ev('window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))');
  const world = () => h.ev(`(function () { Module._acweb_objects(); const o = Module.acwebObjects || [];
    const me = o.find(function (q) { return q.type === 300; }) || o[0] || {};
    return { n: o.length, types: o.map(function (q) { return q.type; }).sort().join(','), me: [Math.round(me.x), Math.round(me.z)], playing: Module._acweb_playing() }; })()`);
  const opts = () => h.ev(`(function () {
    const o = (k) => Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], [k, 0, 0]);
    let ini = ''; try { ini = Module.FS.readFile('/save/colobot.ini', { encoding: 'utf8' }); } catch (e) {}
    const key = (k) => { const m = new RegExp('^' + k + '=(.*)$', 'm').exec(ini); return m ? m[1] : null; };
    return { volume: o('volume'), tooltips: o('tooltips'), ini: { AudioVolume: key('AudioVolume'), Tooltips: key('Tooltips') } }; })()`);
  const menu = async () => { for (let i = 0; i < 4; i++) { await esc(); await h.sleep(2500); if (await u.find(/^Options/, /Button/)) return true; } return false; };
  await h.sleep(9000);

  if (mode === 'save') {
    const o0 = await opts();
    await h.ev(`Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], ['volume', 35, 1])`);
    await h.ev(`Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], ['tooltips', ${1 - o0.tooltips}, 1])`);
    await h.ev(`try { localStorage.setItem('acweb.sound', '1'); } catch (e) {}`);
    ok('Escape opens the pause menu', await menu(), null);
    const w0 = await world();
    await u.tap(/^Save/); await h.sleep(2000);
    await u.tap(/^Save/); await h.sleep(4000);
    await esc(); await h.sleep(1500);
    const o1 = await opts();
    ok('the settings changed in the engine and in colobot.ini', o1.volume === 35 && o1.tooltips === 1 - o0.tooltips && Number(o1.ini.AudioVolume) === 35, [o0, o1]);
    const dump = await h.ev(`(function () { const files = {}; (function walk(d) { let l = []; try { l = Module.FS.readdir(d); } catch (e) { return; }
      for (const n of l) { if (n === '.' || n === '..') continue; const p = d + '/' + n; try { if (Module.FS.isDir(Module.FS.stat(p).mode)) walk(p); else { const b = Module.FS.readFile(p); let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode.apply(null, b.subarray(i, i + 8192)); files[p] = btoa(s); } } catch (e) {} } })('/save');
      const ls = {}; try { for (let i = 0; i < localStorage.length; i++) { const k = localStorage.key(i); ls[k] = localStorage.getItem(k); } } catch (e) {}
      return { files: files, ls: ls }; })()`);
    const savs = Object.keys(dump.files).filter((p) => p.endsWith('/data.sav'));
    ok('a save is written', savs.length > 0, savs);
    fs.writeFileSync(file, JSON.stringify({ world: w0, opts: o1, files: dump.files, ls: dump.ls, commit: await h.ev('acweb.commit || (window.ACWEB && ACWEB.commit) || null') }));
    h.log('carried: ' + Object.keys(dump.files).length + ' files under /save, localStorage keys ' + JSON.stringify(Object.keys(dump.ls)));
  } else {
    const c = JSON.parse(fs.readFileSync(file, 'utf8'));
    const fresh = await opts();
    await h.page.evaluate((c) => {
      for (const p of Object.keys(c.files)) { const dir = p.slice(0, p.lastIndexOf('/')); try { Module.FS.mkdirTree(dir); } catch (e) {}
        const s = atob(c.files[p]), b = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i); Module.FS.writeFile(p, b); }
      try { for (const k of Object.keys(c.ls)) localStorage.setItem(k, c.ls[k]); } catch (e) {}
      return new Promise((res) => Module.FS.syncfs(false, () => res()));
    }, c);
    await h.sleep(2500);
    await h.page.reload();
    await h.page.waitForFunction('window.Module && Module._acweb_playing && Module._acweb_playing() === 1', null, { timeout: 120000 });
    await h.sleep(9000);
    const o = await opts();
    ok('the old build\'s settings are this build\'s after a reload (volume 35, tooltips as set; a fresh visitor here has ' + fresh.volume + ' / ' + fresh.tooltips + ')',
      o.volume === c.opts.volume && o.tooltips === c.opts.tooltips, [c.opts, o]);
    ok('the page\'s own stored choices are read back (localStorage)', await h.ev(`(function () { try { return localStorage.getItem('acweb.sound'); } catch (e) { return null; } })()`) === c.ls['acweb.sound'], Object.keys(c.ls));
    ok('Escape opens the pause menu', await menu(), null);
    await u.tap(/^Load/); await h.sleep(2000);
    const l = await u.find(/saved/, /List/);
    ok('the old save is in the list', !!l, l ? [l.w, l.h] : null);
    if (l) { await u.tapC(l, 0.4, 20 / (l.h * (await u.css()).h)); await h.sleep(800); }
    await h.shot('02-load-list');
    const loads = await h.ev('acweb.levelLoads');
    await u.tap(/^Load/);
    let w1 = null;
    for (let i = 0; i < 60 && !w1; i++) { await h.sleep(250); if (await h.ev('acweb.levelLoads') > loads) w1 = await world(); }
    ok('the old save loads', !!w1 && w1.playing === 1, w1 && w1.playing);
    if (!w1) w1 = await world();
    ok('the same objects as when it was saved on the old build', w1.types === c.world.types, [c.world.n, w1.n]);
    ok('the astronaut where it stood, within 3 m', Math.hypot(w1.me[0] - c.world.me[0], w1.me[1] - c.world.me[1]) <= 3, [c.world.me, w1.me]);
    await h.sleep(6000); await h.shot('03-loaded');
    const a = await world();
    await h.page.keyboard.down('ArrowUp'); await h.sleep(2500); await h.page.keyboard.up('ArrowUp'); await h.sleep(500);
    const b = await world();
    ok('the loaded world runs: the Up key moves the astronaut at least 1 m', Math.hypot(b.me[0] - a.me[0], b.me[1] - a.me[1]) >= 1, [a.me, b.me]);
    await h.shot('04-walked');
  }
  out.ok = out.checks.every((c) => c[1]);
  h.log(out.ok ? 'ALL OK' : 'SOME FAILED', out.checks.filter((c) => c[1]).length + ' of ' + out.checks.length);
  return out;
}
