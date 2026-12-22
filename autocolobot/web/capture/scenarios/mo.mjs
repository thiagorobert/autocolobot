// A real phone, the short options: upright -> "play sideways" -> main menu -> Options (the page's panel, a picture of
// the phone's screen, the controls' sizes) -> each setting changed and read back from the engine and colobot.ini ->
// put back as found (the phone keeps its page storage) -> Done. Query "o=hud": also an exercise's bar (the 40 px buttons).
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { checks: [] };
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const state = () => h.ev(`(function () {
    const o = (k) => Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], [k, 0, 0]);
    const ini = Module.FS.readFile('/save/colobot.ini', { encoding: 'utf8' });
    const key = (k) => { const m = new RegExp('^' + k + '=(.*)$', 'm').exec(ini); return m ? m[1] : null; };
    return { open: !!(acweb.options && acweb.options.open), volume: o('volume'), music: o('music'), tooltips: o('tooltips'), language: o('language'), languages: acweb.options && acweb.options.languages,
             ini: { AudioVolume: key('AudioVolume'), MusicVolume: key('MusicVolume'), Tooltips: key('Tooltips'), Lang: key('Lang') }, inner: [innerWidth, innerHeight], fs: !!document.fullscreenElement };
  })()`);
  const set = (k, v) => h.ev(`Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], ['${k}', ${v}, 1])`);
  await h.sleep(5000);
  if ((await u.el('turnFs')).shown) { await u.tapEl('turnFs'); await h.sleep(3500); }
  if (await u.find(/^Appearance/, /Button/)) { await u.tap(/^OK$/); await h.sleep(2500); }
  const level = !(await u.find(/^Missions/, /Button/));      // ?scene=: a level; its pause menu has the button
  if (level) { await u.tapEl('tMenu'); await h.sleep(700); await u.tapEl('tEsc'); await h.sleep(1500); }
  const s0 = await state();
  out.before = s0;
  await u.tap(/^Options/); await h.sleep(1500);
  const s1 = await state();
  ok('Options opens the panel', s1.open, s1.inner);
  await h.shot('01-panel'); if (h.screen) await h.screen('01-panel-screen');
  const sizes = {};
  for (const id of ['optSnd', 'optVol', 'optMus', 'optTip', 'optLang', 'optAll', 'optDone']) { const e = await u.el(id); if (e.shown) sizes[id] = e.w + 'x' + e.h; }
  out.sizes = sizes;
  ok('every control at least 40 px both ways', Object.values(sizes).every((v) => v.split('x').every((n) => Number(n) >= 40)), sizes);
  await u.tapEl('optVol', 0.3); await u.tapEl('optMus', 0.7); await u.tapEl('optTip');
  const s2 = await state();
  out.changed = s2;
  await h.shot('02-changed'); if (h.screen) await h.screen('02-changed-screen');
  ok('sound effects changed by the slider', s2.volume >= 20 && s2.volume <= 40, [s0.volume, s2.volume]);
  ok('music changed by the slider', s2.music >= 60 && s2.music <= 80, [s0.music, s2.music]);
  ok('tooltips switched', s2.tooltips === 1 - s0.tooltips, [s0.tooltips, s2.tooltips]);
  ok('colobot.ini holds them under the stock keys', Number(s2.ini.AudioVolume) === s2.volume && Number(s2.ini.MusicVolume) === s2.music && Number(s2.ini.Tooltips) === s2.tooltips, s2.ini);
  // as found
  await set('volume', s0.volume); await set('music', s0.music); await set('tooltips', s0.tooltips);
  await u.tapEl('optDone'); await h.sleep(800);
  const s3 = await state();
  ok('Done closes the panel; the settings are as found', !s3.open && s3.volume === s0.volume && s3.music === s0.music && s3.tooltips === s0.tooltips, [s3.volume, s3.music, s3.tooltips]);
  await h.shot('03-done');
  if (level) {      // the object's bar under the phone's screen: the bot selected, its buttons' sizes
    await u.tap(/^Continue|^Resume|Return to/); await h.sleep(1500);
    const sc = (await u.dump()).filter((c) => /Shortcut/.test(c.cls) && c.w > 0);
    if (sc.length) { await u.tapC(sc[sc.length - 1]); await h.sleep(1500); }
    out.hud = await u.sizes();
    h.log('hud', JSON.stringify(out.hud).slice(0, 1500));
    await h.shot('04-hud'); if (h.screen) await h.screen('04-hud-screen');
  }
  out.ok = out.checks.every((c) => c[1]);
  return out;
}
