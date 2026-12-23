// the community levels (index.html, "lv"): the main menu's "Custom levels" button opens the page's panel; a pack is
// fetched (Get), its files are in /save/mods/<id>, Play opens the stock list on its chapter and the level starts; the
// page loaded again still has it (IndexedDB), mounted by the engine at start-up; then every level of the pack is
// started in turn (?scene=custom<chapter><level>) with a picture each, and the pack is removed.
// LVPACK=<id> (default: the first pack), LVKEEP=1 (do not remove), LVMAX=<n> levels at most (default 40),
// LVWATCH=<seconds> each level left alone that long (what moved, how it ended).
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { checks: [], levels: [] };
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const upright = async () => { if ((await u.el('turn')).shown) { await u.tapEl('turnSkip'); await h.sleep(1000); } };
  const start = async () => { await h.sleep(4000); await upright(); if (await u.find(/^OK$/, /Button/)) { await u.tap(/^OK$/); await h.sleep(2000); } };
  const st = (id) => h.ev(`(function () { const L = window.acweb && acweb.levels; if (!L) return null; const r = document.querySelector('#lvList .row[data-id="${id}"]');
    return { open: L.open, row: r ? r.dataset.state : null, note: document.getElementById('lvNote').textContent,
             chapters: Module.ccall('acweb_levels', 'number', ['string', 'number', 'string'], ['', 0, '']),
             files: Module.FS.analyzePath('/save/mods/${id}/levels/custom').exists ? Module.FS.readdir('/save/mods/${id}/levels/custom').filter((n) => n[0] !== '.') : [] }; })()`);
  // the page loaded again, or another address: Playwright's page in the headless window; on a real phone
  // (phoneplay.mjs: no page object) the tab navigates itself and is waited for
  const nav = async (url) => {
    if (h.page) { if (url) await h.page.goto(url); else await h.page.reload(); return; }
    try { await h.ev(url ? 'setTimeout(function () { location.href = ' + JSON.stringify(url) + '; }, 50), 0' : 'setTimeout(function () { location.reload(); }, 50), 0'); } catch (e) { /* the context went with the page */ }
    await h.sleep(1500);
    for (let i = 0; i < 240; i++) { await h.sleep(1000); try { if (await h.ev('!!(window.acweb && acweb.state === "running" && !document.getElementById("loading").classList.contains("shown"))')) break; } catch (e) { /* still loading */ } }
  };
  const names = async () => (await u.dump()).filter((c) => c.name && c.w > 0).map((c) => c.cls + ' "' + c.name.slice(0, 40) + '"');
  await start();
  const packs = await h.ev('(window.acweb && acweb.levels && acweb.levels.packs) || []');
  ok('the build lists community levels', packs.length > 0, packs.map((p) => p.id + ' ' + p.bytes));
  if (!packs.length) { out.ok = false; return out; }
  const pack = packs.find((p) => p.id === process.env.LVPACK) || packs[0], id = pack.id;
  out.pack = id;
  const s0 = await st(id);
  await u.tap(/^Custom levels/); await h.sleep(1500);
  const s1 = await st(id);
  ok('"Custom levels" opens the panel, the main menu stays under it', s1.open && !!(await u.find(/^Missions/, /Button/)), s1);
  ok('not downloaded yet: nothing in /save/mods', s1.row === 'none' && s1.files.length === 0, s1);
  const sizes = {};
  for (const e of ['lvGo-' + id, 'lvStock', 'lvDone']) { const r = await u.el(e); sizes[e] = r.w + 'x' + r.h; }
  ok('the panel\'s buttons at least 44 px high', Object.values(sizes).every((v) => Number(v.split('x')[1]) >= 44), sizes);
  await h.shot('01-panel'); if (h.screen) await h.screen('01-panel-screen');
  await u.tapEl('lvGo-' + id);
  let s2 = null;
  for (let i = 0; i < 120; i++) { await h.sleep(500); s2 = await st(id); if (s2.row !== 'busy') break; }
  ok('Get: the pack is fetched and written', s2.row === 'have' && pack.chapters.every((c) => s2.files.includes(c)) && !s2.note, s2);
  ok('the engine lists its chapters at once', s2.chapters >= s0.chapters + pack.chapters.length, [s0.chapters, s2.chapters]);
  await h.shot('02-got');
  await u.tapEl('lvGo-' + id); await h.sleep(2500);
  const s3 = await st(id), n3 = await names();
  ok('Play: the panel shuts and the stock list of custom levels is open', !s3.open && !(await u.find(/^Missions/, /Button/)) && !!(await u.find(/^Play/, /Button/)), n3.slice(0, 14));
  await h.shot('03-stock-list');
  await u.tap(/^Play/); await h.sleep(12000);
  const o1 = await h.ev('(Module._acweb_objects(), Module.acwebObjects.length)');
  ok('the level starts from the list (objects in the world)', o1 > 0, o1);
  await h.shot('04-played-from-list'); if (h.screen) await h.screen('04-played-screen');
  // again after a reload: kept, and mounted at start-up
  await nav(); await start();
  const s4 = await st(id);
  ok('after a reload the pack is still there and the engine has its chapters', s4.chapters >= s0.chapters + pack.chapters.length && s4.files.length === s2.files.length, s4);
  await u.tap(/^Custom levels/); await h.sleep(1500);
  ok('the panel offers Play', (await st(id)).row === 'have', (await u.el('lvGo-' + id)).text);
  // each level in turn, as ?scene=custom<chapter><level>: the engine's chapter number is the place in its sorted list
  const base = await h.ev('location.origin + location.pathname'), query = await h.ev('location.search');
  const all = await h.ev(`(function () { const FS = Module.FS, out = [];
    const dirs = FS.readdir('/save/mods').filter((n) => n[0] !== '.').flatMap((m) => { try { return FS.readdir('/save/mods/' + m + '/levels/custom').filter((n) => n[0] !== '.').map((c) => [c, '/save/mods/' + m + '/levels/custom/' + c]); } catch (e) { return []; } }).sort((a, b) => a[0] < b[0] ? -1 : 1);
    dirs.forEach((d, i) => { for (const n of FS.readdir(d[1]).sort()) { const m = /^level(\\d{3})$/.exec(n); if (m) out.push([d[0], i + 1, Number(m[1])]); } });
    return out; })()`);
  const watch = Number(process.env.LVWATCH || 0);
  const mine = all.filter((l) => pack.chapters.includes(l[0])).slice(0, Number(process.env.LVMAX || 40));
  for (const [chap, c, l] of mine) {
    const scene = 'custom' + c + String(l).padStart(2, '0');
    await h.ev('window.__lvErr = []');
    await nav(base + (query ? query + '&' : '?') + 'scene=' + scene);
    let state = null, objs = 0;
    for (let i = 0; i < 40; i++) { await h.sleep(1000); state = await h.ev('window.acweb ? acweb.state : null'); if (state === 'running' && i >= 6 && await h.ev('!!acweb.levelLoaded')) break; if (state === 'aborted' || state === 'exited') break; }
    try { objs = await h.ev('(Module._acweb_objects(), Module.acwebObjects.length)'); } catch (e) { objs = -1; }
    const tag = chap + '-' + String(l).padStart(3, '0');
    await h.shot('lvl-' + tag);
    const rec = { chapter: chap, level: l, scene: scene, state: state, objects: objs };
    // the world behind the SatCom's instructions (most levels open on them)
    if (state === 'running' && await u.find(/^SatCom on standby/)) { await u.tap(/^SatCom on standby/); await h.sleep(2500); rec.satcom = true; await h.shot('lvw-' + tag); }
    // LVWATCH=<seconds>: the level left alone (a level that plays itself: who moved, and how it ended)
    if (state === 'running' && watch > 0) {
      const pos = () => h.ev('(Module._acweb_objects(), JSON.stringify(Module.acwebObjects.map((o) => [o.id, o.type, Math.round(o.x), Math.round(o.z)])))');
      const a = JSON.parse(await pos()); let ended = null;
      for (let t = 0; t < watch && !ended; t += 5) { await h.sleep(5000); const n = await names(); const w = n.find((x) => /successfully|accomplished|Well done|failed|lost|Mission/i.test(x) && !/^Button/.test(x)); if (w) ended = [t + 5, w]; }
      const b = new Map(JSON.parse(await pos()).map((o) => [o[0], o]));
      rec.moved = a.filter((o) => b.has(o[0]) && Math.hypot(b.get(o[0])[2] - o[2], b.get(o[0])[3] - o[3]) > 3).map((o) => o[1]);
      rec.gone = a.filter((o) => !b.has(o[0])).length; rec.objectsAfter = b.size; rec.ended = ended; rec.shown = (await names()).slice(0, 8);
      await h.shot('lvz-' + tag);
    }
    out.levels.push(rec);
    h.log('level', chap, l, scene, state, objs, JSON.stringify(rec.moved || ''), JSON.stringify(rec.ended || ''));
  }
  ok('every level of the pack starts', mine.length > 0 && out.levels.every((v) => v.state === 'running' && v.objects > 0), out.levels.filter((v) => !(v.state === 'running' && v.objects > 0)));
  if (process.env.LVKEEP !== '1') {
    await nav(base + query); await start();
    await u.tap(/^Custom levels/); await h.sleep(1500);
    await u.tapEl('lvRm-' + id); await h.sleep(1000);
    const s5 = await st(id);
    ok('removed: no files, the engine\'s list is as at the start', s5.row === 'none' && s5.files.length === 0 && s5.chapters === s0.chapters, s5);
    await h.shot('05-removed');
  }
  out.ok = out.checks.every((c) => c[1]);
  return out;
}
