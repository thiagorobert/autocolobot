// does a level set load in this engine? For sets that are NOT in the build (no licence to pass them on): the files
// of a directory of this machine, laid out as a Colobot mod (levels/custom/<chapter>/...), are written into the test
// browser's own storage (/save/mods/_local, as the page's "lv" panel writes a fetched pack), the page is loaded again
// (the engine mounts it at start-up) and every level is started in turn with a picture each. Nothing is served and
// nothing is built: the files go from the disk into this one headless browser.
// LVDIR=<directory> (required; .bmp pictures must have been stored as .png first), LVMAX=<n> levels at most (60),
// LVWATCH as in lv.mjs is not offered: this is a load check.
import fs from 'node:fs';
import path from 'node:path';
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { checks: [], levels: [] }, root = process.env.LVDIR;
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const start = async () => { await h.sleep(4000); if ((await u.el('turn')).shown) { await u.tapEl('turnSkip'); await h.sleep(1000); } if (await u.find(/^OK$/, /Button/)) { await u.tap(/^OK$/); await h.sleep(2000); } };
  const files = [];
  (function walk(d) { for (const n of fs.readdirSync(d).sort()) { const p = path.join(d, n); if (fs.statSync(p).isDirectory()) walk(p); else if (n[0] !== '.' && !/^thumbs\.db$/i.test(n)) files.push(path.relative(root, p).split(path.sep).join('/')); } })(root);
  await start();
  await h.ev(`(function () { const FS = Module.FS; for (const d of ['/save/mods', '/save/mods/_local']) if (!FS.analyzePath(d).exists) FS.mkdir(d); })()`);
  let bytes = 0;
  for (const f of files) {
    const b = fs.readFileSync(path.join(root, f)); bytes += b.length;
    await h.ev(`(function () { const FS = Module.FS, p = '/save/mods/_local/' + ${JSON.stringify(f)}, parts = p.split('/'); let d = '';
      for (const s of parts.slice(1, -1)) { d += '/' + s; if (!FS.analyzePath(d).exists) FS.mkdir(d); }
      FS.writeFile(p, Uint8Array.from(atob(${JSON.stringify(b.toString('base64'))}), (c) => c.charCodeAt(0))); })()`);
  }
  await h.ev(`Module.FS.writeFile('/save/mods/_local/acweb-pack.json', '{"file":"local test"}')`);
  await h.ev('new Promise((res) => Module.FS.syncfs(false, res))');
  await h.page.reload(); await start();
  const all = await h.ev(`(function () { const FS = Module.FS, out = [], root = '/save/mods/_local/levels/custom';
    const dirs = FS.readdir(root).filter((n) => n[0] !== '.' && FS.isDir(FS.stat(root + '/' + n).mode)).sort();
    dirs.forEach((d, i) => { for (const n of FS.readdir(root + '/' + d).sort()) { const m = /^level(\\d{3})$/.exec(n); if (m) out.push([d, i + 1, Number(m[1])]); } });
    return { levels: out, chapters: Module.ccall('acweb_levels', 'number', ['string', 'number', 'string'], ['', 0, '']), dirs: dirs }; })()`);
  ok('written (' + files.length + ' files, ' + bytes + ' bytes) and listed by the engine after a reload', all.chapters === all.dirs.length && all.levels.length > 0, { chapters: all.chapters, dirs: all.dirs, levels: all.levels.length });
  const base = await h.ev('location.origin + location.pathname'), query = await h.ev('location.search');
  for (const [chap, c, l] of all.levels.slice(0, Number(process.env.LVMAX || 60))) {
    const scene = 'custom' + c + String(l).padStart(2, '0'), tag = chap + '-' + String(l).padStart(3, '0');
    await h.page.goto(base + (query ? query + '&' : '?') + 'scene=' + scene);
    let state = null, objs = 0;
    for (let i = 0; i < 40; i++) { await h.sleep(1000); state = await h.ev('window.acweb ? acweb.state : null'); if (state === 'running' && i >= 6 && await h.ev('!!acweb.levelLoaded')) break; if (state === 'aborted' || state === 'exited') break; }
    try { objs = await h.ev('(Module._acweb_objects(), Module.acwebObjects.length)'); } catch (e) { objs = -1; }
    await h.shot('lvl-' + tag);
    if (state === 'running' && await u.find(/^SatCom on standby/)) { await u.tap(/^SatCom on standby/); await h.sleep(2500); await h.shot('lvw-' + tag); }
    out.levels.push({ chapter: chap, level: l, scene: scene, state: state, objects: objs });
    h.log('level', chap, l, scene, state, objs);
  }
  ok('every level starts', out.levels.length > 0 && out.levels.every((v) => v.state === 'running' && v.objects > 0), out.levels.filter((v) => !(v.state === 'running' && v.objects > 0)));
  out.ok = out.checks.every((c) => c[1]);
  return out;
}
