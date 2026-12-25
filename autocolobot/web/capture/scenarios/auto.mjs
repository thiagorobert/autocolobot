// "Auto" (round 33): on a level with a ready-made program the button shows, a press lets the program play, a second
// press hands the controls back; a win by Auto leaves the saves as they were and is kept by the page as watched.
// playdrive.mjs --scene <level> [--mobile 915x412@2.625]; AUTO_THROTTLE=<rate>; AUTO_MODE=win (default: wait for the win, AUTO_WAIT real s)
// | stop (press, wait AUTO_STOP_AT s, press again, watch 6 s) | none (a level without one: no button).
const MODE = process.env.AUTO_MODE || 'win', WAIT = Number(process.env.AUTO_WAIT || 240), STOP_AT = Number(process.env.AUTO_STOP_AT || 4);
// AUTO_THROTTLE=<rate>: DevTools CPU throttling from the press on (a slow phone or laptop); not during the page's load
const THROTTLE = Number(process.env.AUTO_THROTTLE || 1);
// every file under /save with its size and a sum of its bytes (the saves, the profile, the settings)
const FILES = `(function () { const out = {}; (function walk(d) { for (const n of Module.FS.readdir(d)) { if (n === '.' || n === '..') continue;
  const p = d + '/' + n, s = Module.FS.stat(p); if (Module.FS.isDir(s.mode)) walk(p); else { const b = Module.FS.readFile(p); let h = 0;
  for (let i = 0; i < b.length; i++) h = (h * 31 + b[i]) >>> 0; out[p] = b.length + ':' + h; } } })('/save'); return JSON.stringify(out); })()`;
const TEXT = `(function () { const out = {}; (function walk(d) { for (const n of Module.FS.readdir(d)) { if (n === '.' || n === '..') continue;
  const p = d + '/' + n, s = Module.FS.stat(p); if (Module.FS.isDir(s.mode)) walk(p); else if (/\\.(gam|ini)$/.test(n)) out[p] = Module.FS.readFile(p, { encoding: 'utf8' }); } })('/save'); return JSON.stringify(out); })()`;
const STATE = `JSON.stringify({ level: acweb.autoPlay && acweb.autoPlay.level, shown: acweb.autoPlay && acweb.autoPlay.shown, on: acweb.autoPlay && acweb.autoPlay.on,
  used: acweb.autoPlay && acweb.autoPlay.used, wins: acweb.autoPlay && acweb.autoPlay.wins, playing: Module._acweb_playing(), t: +Module._acweb_gametime().toFixed(1),
  bar: ['auto', 'tAuto'].map(function (i) { const e = document.getElementById(i), r = e.getBoundingClientRect(); return [i, getComputedStyle(e).display !== 'none' && r.width > 0, Math.round(r.width), Math.round(r.height), e.textContent]; }),
  watched: localStorage.getItem('acweb.autoWatched'), hint: document.getElementById('hint').classList.contains('shown') ? document.getElementById('hint').textContent : '' })`;
const ME = `(function () { Module._acweb_objects(); const o = Module.acwebObjects.find(function (o) { return o.type === 300; }); return o ? JSON.stringify([o.x, o.z]) : 'null'; })()`;
export default async function (h) {
  const out = { mode: MODE };
  const st = async () => JSON.parse(await h.ev(STATE));
  const press = async () => {
    const id = (await h.ev('document.body.classList.contains("touch")')) ? 'tAuto' : 'auto';
    const r = JSON.parse(await h.ev(`JSON.stringify(document.getElementById('${id}').getBoundingClientRect())`));
    const p = { x: r.x + r.width / 2, y: r.y + r.height / 2 };
    if (id === 'tAuto') { await h.touch('touchStart', [p]); await h.sleep(60); await h.touch('touchEnd', []); } else await h.page.mouse.click(p.x, p.y);
    return id;
  };
  await h.sleep(2500);
  out.before = await st();
  const files0 = await h.ev(FILES), text0 = await h.ev(TEXT);
  await h.shot('01-before');
  if (MODE === 'none' || !out.before.shown) return out;
  out.button = await press();
  if (THROTTLE > 1) { await h.cdp.send('Emulation.setCPUThrottlingRate', { rate: THROTTLE }); out.throttle = THROTTLE; }
  await h.sleep(STOP_AT * 1000);
  out.driving = await st();
  out.me1 = await h.ev(ME);
  await h.shot('02-driving');
  if (MODE === 'save') {
    // a save made while Auto drives: none of Auto's programs in it, the game marked as Auto's; loaded again: still marked
    const { ui } = await import('../playui.mjs');
    const u = ui(h);
    const esc = 'window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))';
    await h.ev(esc); await h.sleep(2000);
    out.saveMenu = await u.tap(/^Save/); await h.sleep(2000);
    out.saveDone = await u.tap(/^Save/); await h.sleep(4000);
    await h.shot('03-saved');
    out.save = JSON.parse(await h.ev(`(function () { const d = '/save/savegame/Player', out = { dirs: [] };
      for (const n of Module.FS.readdir(d)) { if (n[0] === '.' || !Module.FS.isDir(Module.FS.stat(d + '/' + n).mode)) continue;
        const files = Module.FS.readdir(d + '/' + n).filter(function (f) { return f[0] !== '.'; }); out.dirs.push([n, files]);
        if (files.indexOf('data.sav') >= 0) { const t = Module.FS.readFile(d + '/' + n + '/data.sav', { encoding: 'utf8' }).split('\\n');
          out.mission = t.filter(function (l) { return /^Mission/.test(l); });
          out.units = t.filter(function (l) { return /type=(Me|WheeledGrabber|PracticeBot|WheeledShooter)\\b/.test(l); }).map(function (l) { return l.replace(/ (pos|angle|zoom|camera|pyro|trainer|option|ignoreBuildCheck|proxyActivate|burnMode|selectable|magnifyDamage|range|cmdline|aimV|aimH|energy|shield|clip|lock)\\S*=\\S+/g, ''); });
          out.auto = t.filter(function (l) { return /auto/.test(l); }).length; } }
      return JSON.stringify(out); })()`));
    out.afterSave = await st();          // (Auto goes on after the save)
    await h.ev(esc); await h.sleep(2000);
    await u.tap(/^Load/); await h.sleep(2000);
    { const l = await u.find(/./, /List/); if (l) { await u.tapC(l, 0.4, 20 / (l.h * (await u.css()).h)); await h.sleep(800); } }
    await u.tap(/^Load/); await h.sleep(12000);
    out.loaded = await st();
    out.me3 = await h.ev(ME);
    await h.sleep(4000);
    out.me4 = await h.ev(ME);
    await h.shot('04-loaded');
    return out;
  }
  if (MODE === 'stop') {
    await press(); await h.sleep(1500);
    out.stopped = await st();
    out.me2 = await h.ev(ME);
    await h.sleep(4000);
    out.me3 = await h.ev(ME);      // (the astronaut stands where the stop left it)
    await h.shot('03-stopped');
    await press(); await h.sleep(3000);   // and once more: Auto takes over again from where things are
    out.again = await st();
    out.sameFiles = (await h.ev(FILES)) === files0;
    return out;
  }
  const t0 = Date.now();
  let s = out.driving;
  while (s.wins < 1 && Date.now() - t0 < WAIT * 1000) { await h.sleep(1000); s = await st(); if (s.playing) out.last = s; }
  out.won = s;
  out.realSeconds = Math.round((Date.now() - t0) / 1000) + STOP_AT;
  await h.shot('03-won');
  await h.sleep(5000);
  await h.shot('04-after');
  out.after = await st();
  const files1 = await h.ev(FILES);
  out.sameFiles = files1 === files0;
  if (!out.sameFiles) {
    const a = JSON.parse(files0), b = JSON.parse(files1), t0 = JSON.parse(text0), t1 = JSON.parse(await h.ev(TEXT));
    out.changed = Object.keys(b).filter((k) => a[k] !== b[k]).concat(Object.keys(a).filter((k) => !(k in b)));
    // what changed in them, line by line (the profile's and the settings' files are text)
    out.diff = {};
    for (const k of out.changed) { const x = (t0[k] || '').split('\n'), y = (t1[k] || '').split('\n');
      out.diff[k] = { was: x.filter((l) => y.indexOf(l) < 0).slice(0, 8), now: y.filter((l) => x.indexOf(l) < 0).slice(0, 8) }; }
  }
  return out;
}
