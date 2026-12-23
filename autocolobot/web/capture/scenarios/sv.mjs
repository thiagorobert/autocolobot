// a save holds the world it saved (--scene <level> --query "sltrace=1[&svwait=<s>][&svnoskip=1]"): the landing film is
// ended, the level plays for svwait seconds (default 0), a save is written from the pause menu and loaded back.
// The engine's own account of the world (COLOBOT_SLTRACE: one line per object with its position, heading, scale,
// shield, energy, programs, the running program and where it stands, what it carries; and a checksum) is taken when
// the save has been written and when it has been read, before a frame runs. Checks: the two are equal (count, checksum,
// line by line); the page did not abort; the loaded world runs: its game time advances, the programs that ran still
// run, and at least one of them moves on (its place in the program or its object's position changes).
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { checks: [] };
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const esc = () => h.ev('window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))');
  const q = new URLSearchParams(await h.ev('location.search'));
  const wait = Number(q.get('svwait') || 0);
  const sl = () => h.ev('(Module.acwebSl || []).map(function (e) { return { what: e.what, objects: e.objects, sum: e.sum.toString(16), lines: e.lines }; })');
  const world = () => h.ev('(function () { Module._acweb_world(); const w = Module.acwebWorld; return { objects: w.objects, sum: w.sum.toString(16), lines: w.lines, t: Module._acweb_gametime(), playing: Module._acweb_playing() }; })()');
  const parse = (lines) => { const m = new Map(); for (const l of lines.split('\n')) { const id = /^id=(\d+) /.exec(l); if (id) m.set(Number(id[1]), l); } return m; };
  const field = (l, k) => { const m = new RegExp(' ' + k + '=(\\S+)').exec(l); return m ? m[1] : null; };
  const running = (m) => [...m.values()].filter((l) => { const r = field(l, 'run'); return r !== null && Number(r) >= 0; });

  await h.sleep(9000);
  if (await u.find(/^SatCom on standby/)) { await u.tap(/^SatCom on standby/); await h.sleep(1500); }
  const w0 = await world();
  ok('the level plays', w0.playing === 1 && w0.objects > 0, [w0.objects, w0.playing]);
  // (a mission's landing film takes the first Escape: it ends the film; the next one opens the menu)
  if (!q.get('svnoskip')) { await esc(); await h.sleep(2500); }
  if (await u.find(/^Options/, /Button/)) { await esc(); await h.sleep(1500); }       // (no film: the menu opened; closed again)
  if (wait > 0) await h.sleep(wait * 1000);
  let tries = 0;
  for (; tries < 4; tries++) { if (await u.find(/^Options/, /Button/)) break; await esc(); await h.sleep(2500); }
  ok('Escape opens the pause menu', !!(await u.find(/^Options/, /Button/)), tries);
  const before = await world(); out.savedAt = before.t;
  await u.tap(/^Save/); await h.sleep(2000);
  await u.tap(/^Save/); await h.sleep(3500);
  const s1 = await sl(); const wr = s1.filter((e) => e.what === 'write').pop();
  ok('a save is written (the engine\'s trace has it)', !!wr, wr ? [wr.objects, wr.sum] : s1.length);
  if (!wr) { out.ok = false; return out; }
  out.write = { objects: wr.objects, sum: wr.sum }; out.writeLines = wr.lines.split('\n');
  // svold=<program>: the save is made as one written before the hatched insects kept their program's name (its
  // script params are taken out of data.sav; the stack file still says it runs). It must load without an abort;
  // that insect has no program then, so the world's lines differ in it and only in it.
  const old = q.get('svold');
  if (old) {
    const n = await h.ev(`(function () { let best = null; (function walk(d) { let l = []; try { l = Module.FS.readdir(d); } catch (e) { return; }
      for (const n of l) { if (n === '.' || n === '..') continue; const p = d + '/' + n; try { const st = Module.FS.stat(p); if (Module.FS.isDir(st.mode)) walk(p); else if (n === 'data.sav' && (!best || st.mtime > best.t)) best = { p: p, t: st.mtime }; } catch (e) {} } })('/save/savegame');
      if (!best) return -1; let k = 0; const t = Module.FS.readFile(best.p, { encoding: 'utf8' }).split('\\n').map(function (l) {
        if (l.indexOf('script1="${old}"') < 0 || l.indexOf('lock=1') < 0) return l; k++;
        return l.replace(/ script1="[^"]*"/, '').replace(/ scriptReadOnly1=\\d/, '').replace(/ scriptRunnable1=\\d/, ''); }).join('\\n');
      Module.FS.writeFile(best.p, t); return k; })()`);
    ok('an old save is made of it: the hatching insect\'s program name taken out', n > 0, n);
  }
  // svegg=<program>: the eggs' program is named as a save written before named it, by its resolved path (ai/<program>)
  const egg = q.get('svegg');
  if (egg) {
    const n = await h.ev(`(function () { let best = null; (function walk(d) { let l = []; try { l = Module.FS.readdir(d); } catch (e) { return; }
      for (const n of l) { if (n === '.' || n === '..') continue; const p = d + '/' + n; try { const st = Module.FS.stat(p); if (Module.FS.isDir(st.mode)) walk(p); else if (n === 'data.sav' && (!best || st.mtime > best.t)) best = { p: p, t: st.mtime }; } catch (e) {} } })('/save/savegame');
      if (!best) return -1; const t = Module.FS.readFile(best.p, { encoding: 'utf8' }); const k = t.split('aParamString="${egg}"').length - 1;
      Module.FS.writeFile(best.p, t.split('aParamString="${egg}"').join('aParamString="ai/${egg}"')); return k; })()`);
    ok('an old save is made of it: the eggs name their program by its path', n > 0, n);
  }
  await h.sleep(500);
  if (!(await u.find(/^Load/, /Button/))) { await esc(); await h.sleep(1500); }
  await u.tap(/^Load/); await h.sleep(2000);
  { const l = await u.find(/saved/, /List/); if (l) { await u.tapC(l, 0.4, 20 / (l.h * (await u.css()).h)); await h.sleep(800); } }
  await u.tap(/^Load/);
  let rd = null, alive = true;
  for (let i = 0; i < 40 && !rd; i++) {
    await h.sleep(500);
    try { rd = (await sl()).filter((e) => e.what === 'read').pop() || null; } catch (e) { alive = false; break; }
  }
  const errs = () => h.ev('(window.acweb && acweb.aborted) ? String(acweb.aborted) : ""').catch(() => 'page gone');
  ok('the save is read (no abort)', alive && !!rd, rd ? [rd.objects, rd.sum] : await errs());
  if (!rd) { await h.shot('02-not-loaded'); out.ok = false; return out; }
  out.read = { objects: rd.objects, sum: rd.sum }; out.readLines = rd.lines.split('\n');
  const a = parse(wr.lines), b = parse(rd.lines), diff = [];
  for (const [id, l] of a) { if (!b.has(id)) diff.push('- ' + l); else if (b.get(id) !== l) diff.push('w ' + l, 'r ' + b.get(id)); }
  for (const [id, l] of b) if (!a.has(id)) diff.push('+ ' + l);
  out.diff = diff;
  ok('the same number of objects', wr.objects === rd.objects, [wr.objects, rd.objects]);
  if (old) ok('an old save: only the insects without their program differ', diff.length > 0 && diff.every((l) => l[0] !== '-' && l[0] !== '+' && / type=50[2-5] /.test(l)) , diff.slice(0, 4));
  else ok('the same world: checksum of every object\'s line (position, heading, scale, shield, energy, programs, running program and its place, cargo, battery)',
    wr.sum === rd.sum, [wr.sum, rd.sum]);
  if (!old) ok('no object differs', diff.length === 0, diff.slice(0, 12));
  const ran = running(a).length - (old ? diff.length / 2 : 0);
  ok('the programs that ran when saved run when loaded' + (old ? ' (but the insects without one)' : ''), running(b).length === ran, [ran, running(b).length]);
  // the loaded world runs
  await h.sleep(1500);
  const l0 = await world(); await h.shot('03-loaded');
  await h.sleep(6000);
  const l1 = await world();
  ok('the loaded level plays and its time advances', l1.playing === 1 && l1.t > l0.t + 3, [l0.t, l1.t].map((t) => Math.round(t * 10) / 10));
  const m0 = parse(l0.lines), m1 = parse(l1.lines);
  let moved = 0, kept = 0;
  for (const l of running(m0)) { const id = Number(/^id=(\d+)/.exec(l)[1]); const n = m1.get(id); if (!n) continue;
    if (Number(field(n, 'run')) >= 0) kept++;
    if (field(n, 'at') !== field(l, 'at') || field(n, 'pos') !== field(l, 'pos') || field(n, 'dir') !== field(l, 'dir')) moved++; }
  out.running = { saved: ran, after: running(m0).length, kept, moved };
  if (ran > 0) ok('programs go on: of those running after the load, some move on in 6 s (place in the program, position or heading)', moved > 0, out.running);
  else h.log('no program was running when saved');
  // a hatching insect (small, locked, in an egg) grows up and is let go
  if (wait > 0 && q.get('svhatch')) {
    const small = [...b.values()].filter((l) => Number(field(l, 'zoom')) < 1 || (field(l, 'lock') === '1' && /type=50[2-5] /.test(l)));
    await h.sleep(Number(q.get('svhatch')) * 1000);
    const l2 = parse((await world()).lines);
    const grown = small.filter((l) => { const n = l2.get(Number(/^id=(\d+)/.exec(l)[1])); return n && Number(field(n, 'zoom')) === 1 && field(n, 'lock') === '0' && Number(field(n, 'run')) >= 0; });
    out.hatch = { small: small.length, grown: grown.length };
    ok('the insects that were hatching when saved are grown, let go and run their program ' + q.get('svhatch') + ' s later', small.length > 0 && grown.length === small.length, out.hatch);
  }
  if (egg) {
    const had = [...b.values()].filter((l) => l.indexOf('[' + egg + ':1]') >= 0).length;
    await h.sleep(Number(q.get('svhatch') || 20) * 1000);
    const now = [...parse((await world()).lines).values()].filter((l) => l.indexOf('[' + egg + ':1]') >= 0 && Number(field(l, 'run')) >= 0).length;
    ok('an insect hatches after the load with its program, compiled and running', now > had, [had, now]);
  }
  await h.shot('04-later');
  out.ok = out.checks.every((c) => c[1]);
  h.log(out.ok ? 'ALL OK' : 'SOME FAILED', out.checks.filter((c) => c[1]).length + ' of ' + out.checks.length);
  return out;
}
