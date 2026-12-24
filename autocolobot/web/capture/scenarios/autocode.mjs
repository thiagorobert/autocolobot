// "Show code" (int17): the page's panel with every program Auto has for the level (one heading per unit, comments
// kept). playdrive.mjs --scene <level> [--mobile 915x412@2.625]. Opens it before and while Auto plays, scrolls to the
// end, closes it by Esc, by Close and by a press beside it; the game plays on and still gets its keys afterwards.
export default async function (h) {
  const out = {};
  const touch = await h.ev('document.body.classList.contains("touch")');
  const t = async () => +(await h.ev('Module._acweb_gametime()')).toFixed(1);
  const tap = async (sel) => {
    const r = JSON.parse(await h.ev(`JSON.stringify(document.querySelector('${sel}').getBoundingClientRect())`));
    const p = { x: r.x + r.width / 2, y: r.y + r.height / 2 };
    if (touch) { await h.touch('touchStart', [p]); await h.sleep(60); await h.touch('touchEnd', []); } else await h.page.mouse.click(p.x, p.y);
  };
  const state = async () => JSON.parse(await h.ev(`(function () { const b = document.getElementById('autoCodeBox'), y = b.lastChild, r = b.getBoundingClientRect();
    return JSON.stringify({ open: getComputedStyle(b).display !== 'none', box: [Math.round(r.width), Math.round(r.height)],
      heads: Array.from(b.querySelectorAll('h3')).map(function (e) { return e.textContent; }), intro: (b.querySelector('p') || {}).textContent || '',
      lines: b.textContent.split('\\n').length, comments: (b.textContent.match(/\\/\\//g) || []).length, scroll: Math.round(y.scrollTop), max: y.scrollHeight - y.clientHeight,
      font: b.querySelector('pre') ? getComputedStyle(b.querySelector('pre')).fontSize : '' }); })()`));
  const btn = touch ? '#tAutoCode' : '#autoCode';
  await h.sleep(2500);
  out.button = await h.ev(`getComputedStyle(document.querySelector('${btn}')).display !== 'none'`);
  await tap(btn); await h.sleep(1500);
  out.first = await state();
  await h.shot('01-code-top');
  const t0 = await t(); await h.sleep(2000); out.playsBehind = (await t()) > t0 + 0.5;
  await h.ev(`(function () { const y = document.getElementById('autoCodeBox').lastChild; y.scrollTop = y.scrollHeight; })()`);
  await h.sleep(400);
  out.end = await state();
  await h.shot('02-code-end');
  if (touch) await tap('#autoCodeBox .head button'); else await h.page.keyboard.press('Escape');
  await h.sleep(800);
  out.closed1 = !(await state()).open;
  out.stillPlaying = (await h.ev('Module._acweb_playing()')) === 1;   // (Esc did not open the game's pause menu)
  const t1 = await t(); await h.sleep(1500); out.playsOn = (await t()) > t1 + 0.5;
  await tap(touch ? '#tAuto' : '#auto'); await h.sleep(6000);
  out.auto = await h.ev('acweb.autoPlay.on');
  await tap(btn); await h.sleep(1200);
  out.second = (await state()).open;
  await h.shot('03-code-while-auto');
  if (touch) { await h.touch('touchStart', [{ x: 6, y: 200 }]); await h.sleep(60); await h.touch('touchEnd', []); } else await tap('#autoCodeBox .head button');
  await h.sleep(800);
  out.closed2 = !(await state()).open;
  out.autoStill = await h.ev('acweb.autoPlay.on');
  await h.shot('04-closed');
  return out;
}
