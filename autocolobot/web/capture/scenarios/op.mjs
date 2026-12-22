// the short options under a finger (index.html, "the short options"): the main menu's Options button opens the page's
// panel, not the stock screens; each setting is changed, the page is loaded again and the settings are read back (the
// engine's getters and /save/colobot.ini); "All options" opens the stock screens; the same from the pause menu.
// With a mouse (no touch layer): the stock screens open and there is no panel. Query optlang=all: the language too.
import { ui } from '../playui.mjs';
export default async function (h) {
  const u = ui(h), out = { checks: [] };
  const ok = (name, pass, got) => { out.checks.push([name, !!pass, got]); h.log(pass ? 'ok  ' : 'FAIL', name, JSON.stringify(got)); };
  const state = () => h.ev(`(function () {
    const o = (k) => Module.ccall('acweb_option', 'number', ['string', 'number', 'number'], [k, 0, 0]);
    const ini = Module.FS.readFile('/save/colobot.ini', { encoding: 'utf8' });
    const key = (k) => { const m = new RegExp('^' + k + '=(.*)$', 'm').exec(ini); return m ? m[1] : null; };
    return { open: !!(acweb.options && acweb.options.open), panel: !!acweb.options, volume: o('volume'), music: o('music'), tooltips: o('tooltips'), language: o('language'),
             sound: localStorage.getItem('acweb.sound'), ini: { AudioVolume: key('AudioVolume'), MusicVolume: key('MusicVolume'), Tooltips: key('Tooltips'), Lang: key('Lang') } };
  })()`);
  const el = u.el, tapEl = u.tapEl;
  const esc = () => h.ev('window.dispatchEvent(new KeyboardEvent("keydown", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true})); window.dispatchEvent(new KeyboardEvent("keyup", {code: "Escape", key: "Escape", keyCode: 27, which: 27, bubbles: true}))');
  const all = await h.ev('/optlang=all/.test(location.search)');
  // a phone held upright: "Stay upright" (the panel is the page's own, so it must serve there too)
  const upright = async () => { if ((await u.el('turn')).shown) { await u.tapEl('turnSkip'); await h.sleep(1000); } };
  await h.sleep(4000); await upright();
  if (await u.find(/^OK$/, /Button/)) { await u.tap(/^OK$/); await h.sleep(2000); }
  const s0 = await state();
  out.before = s0;
  await u.tap(/^Options/); await h.sleep(1500);
  const s1 = await state();
  if (!s0.panel) {      // a mouse and a keyboard: the stock screens, no panel
    ok('desktop: no panel', !s1.open && !s1.panel, s1.open);
    ok('desktop: the stock options screens open', !!(await u.find(/^Game/, /Button/)) && !!(await u.find(/^Graphics/, /Button/)), (await u.sizes()).slice(0, 6));
    await h.shot('01-desktop-stock');
    out.ok = out.checks.every((c) => c[1]);
    return out;
  }
  ok('Options opens the panel', s1.open, s1.open);
  ok('the stock screens stay shut (the main menu is under the panel)', !(await u.find(/^Graphics/, /Button/)) && !!(await u.find(/^Missions/, /Button/)), null);
  await h.shot('01-panel');
  const sizes = {};
  for (const id of ['optSnd', 'optVol', 'optMus', 'optTip', 'optLang', 'optAll', 'optDone']) { const e = await el(id); if (e.shown) sizes[id] = e.w + 'x' + e.h; }
  out.sizes = sizes;
  ok('every control at least 40 px both ways', Object.values(sizes).every((v) => v.split('x').every((n) => Number(n) >= 40)), sizes);
  out.languages = await h.ev('acweb.options.languages');
  // change each: the sliders by a finger on their track, the buttons by a tap, the list by its value (a phone
  // shows its own picker for a list: not a thing a test can tap)
  await tapEl('optVol', 0.3); await tapEl('optMus', 0.7); await tapEl('optTip');
  if ((await el('optSnd')).shown) await tapEl('optSnd');
  const wantLang = all ? 1 : s0.language;
  if (all) { await h.ev('(function () { const s = document.getElementById("optLang"); s.value = "1"; s.dispatchEvent(new Event("change", { bubbles: true })); })()'); await h.sleep(1500); }
  const s2 = await state();
  out.changed = s2;
  await h.shot('02-changed');
  ok('sound effects changed by the slider', s2.volume !== s0.volume && s2.volume >= 20 && s2.volume <= 40, [s0.volume, s2.volume]);
  ok('music changed by the slider', s2.music !== s0.music && s2.music >= 60 && s2.music <= 80, [s0.music, s2.music]);
  ok('tooltips switched', s2.tooltips === 1 - s0.tooltips, [s0.tooltips, s2.tooltips]);
  ok('language set', s2.language === wantLang, [s0.language, s2.language]);
  ok('colobot.ini holds them under the stock keys', Number(s2.ini.AudioVolume) === s2.volume && Number(s2.ini.MusicVolume) === s2.music && Number(s2.ini.Tooltips) === s2.tooltips && (!all || s2.ini.Lang === 'fr'), s2.ini);
  await tapEl('optDone');
  const s3 = await state();
  ok('Done closes the panel, the main menu is there', !s3.open && !!(await u.find(/^Missions/, /Button/)), s3.open);
  await h.sleep(2500);      // the page keeps /save a moment after a file is written
  await h.page.reload();
  await h.page.waitForFunction('window.acweb && acweb.state === "running" && !document.getElementById("loading").classList.contains("shown")', null, { timeout: 180000 });
  await h.sleep(4000); await upright();
  if (await u.find(/^OK$/, /Button/)) { await u.tap(/^OK$/); await h.sleep(2000); }
  const s4 = await state();
  out.reloaded = s4;
  ok('after a reload: the same settings', s4.volume === s2.volume && s4.music === s2.music && s4.tooltips === s2.tooltips && s4.language === s2.language && s4.sound === s2.sound,
    [s4.volume, s4.music, s4.tooltips, s4.language, s4.sound]);
  await u.tap(/^Options/); await h.sleep(1500);
  await h.shot('03-reloaded-panel');
  const shown = { vol: (await el('optVol')).text, mus: (await el('optMus')).text, tip: (await el('optTip')).text, lang: (await el('optLang')).text };
  ok('the panel shows them', Number(shown.vol) === s2.volume && Number(shown.mus) === s2.music && shown.tip === (s2.tooltips ? 'On' : 'Off') && (!all || shown.lang === '1'), shown);
  // "All options": the stock screens, with the same values (the Sound tab's sliders are the engine's own)
  await tapEl('optAll'); await h.sleep(1500);
  ok('All options opens the stock screens', !(await state()).open && !!(await u.find(/^Graphics/, /Button/)), (await u.sizes()).slice(0, 5));
  await h.shot('04-stock');
  await u.tap(/Back|^OK$|Done/); await h.sleep(1500);
  ok('back in the main menu', !!(await u.find(/^Missions/, /Button/)), null);
  // in a level: the pause menu's Options
  await u.tap(/^Missions/); await h.sleep(2000);
  await u.tap(/^Play/); await h.sleep(14000);
  await esc(); await h.sleep(1500);
  await u.tap(/^Options/); await h.sleep(1500);
  await h.shot('05-level-panel');
  ok('pause menu: Options opens the panel over it', (await state()).open && !!(await u.find(/^Options/, /Button/)), null);
  await tapEl('optTip');
  const s5 = await state();
  ok('tooltips switched back in the level', s5.tooltips === s0.tooltips && Number(s5.ini.Tooltips) === s0.tooltips, [s5.tooltips, s5.ini.Tooltips]);
  await tapEl('optDone');
  ok('Done: the pause menu is still open', !(await state()).open && !!(await u.find(/^Options/, /Button/)), null);
  await u.tap(/^Options/); await h.sleep(1000); await tapEl('optAll'); await h.sleep(1500);
  ok('pause menu: All options opens the stock screens', !!(await u.find(/^Graphics/, /Button/)), null);
  await h.shot('06-level-stock');
  out.ok = out.checks.every((c) => c[1]);
  return out;
}
