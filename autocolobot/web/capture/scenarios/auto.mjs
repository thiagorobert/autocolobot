// "Auto" (round 33): on a level with a ready-made program the button shows, a press lets the program play, a second
// press hands the controls back; a win by Auto leaves the saves as they were and is kept by the page as watched.
// playdrive.mjs --scene <level> [--mobile 915x412@2.625]; AUTO_MODE=win (default: wait for the win, AUTO_WAIT real s)
// | stop (press, wait AUTO_STOP_AT s, press again, watch 6 s) | none (a level without one: no button).
const MODE = process.env.AUTO_MODE || 'win', WAIT = Number(process.env.AUTO_WAIT || 240), STOP_AT = Number(process.env.AUTO_STOP_AT || 4);
// every file under /save with its size and a sum of its bytes (the saves, the profile, the settings)
const FILES = `(function () { const out = {}; (function walk(d) { for (const n of Module.FS.readdir(d)) { if (n === '.' || n === '..') continue;
  const p = d + '/' + n, s = Module.FS.stat(p); if (Module.FS.isDir(s.mode)) walk(p); else { const b = Module.FS.readFile(p); let h = 0;
  for (let i = 0; i < b.length; i++) h = (h * 31 + b[i]) >>> 0; out[p] = b.length + ':' + h; } } })('/save'); return JSON.stringify(out); })()`;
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
  const files0 = await h.ev(FILES);
  await h.shot('01-before');
  if (MODE === 'none' || !out.before.shown) return out;
  out.button = await press();
  await h.sleep(STOP_AT * 1000);
  out.driving = await st();
  out.me1 = await h.ev(ME);
  await h.shot('02-driving');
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
  if (!out.sameFiles) { const a = JSON.parse(files0), b = JSON.parse(files1); out.changed = Object.keys(b).filter((k) => a[k] !== b[k]).concat(Object.keys(a).filter((k) => !(k in b))); }
  return out;
}
