// For the scenarios of playdrive.mjs and phoneplay.mjs: find the game's controls by name (acweb_ui_dump), tap and measure them.
//   import { ui } from "<repo>/autocolobot/web/capture/playui.mjs";  const u = ui(h);  await u.tap(/^Missions/);
export function ui(h) {
  const u = {};
  u.dump = async () => (await h.ev("Module.ccall('acweb_ui_dump','string',[],[])")).split('\n').filter(Boolean).map((l) => {
    const f = l.split('\t'); return { id: +f[0], cls: f[1].replace(/^N2Ui\d+C?|E$/g, ''), x: +f[2], y: +f[3], w: +f[4], h: +f[5], on: f[6] === '1', name: f[7] || '' };
  });
  u.css = async () => h.ev('(function () { const r = document.getElementById("canvas").getBoundingClientRect(); return { w: r.width, h: r.height }; })()');
  u.find = async (re, cls) => (await u.dump()).find((c) => re.test(c.name) && (!cls || cls.test(c.cls)) && c.w > 0);
  u.tapC = async (c, fx, fy) => h.tap(c.x + c.w * (fx === undefined ? 0.5 : fx), c.y + c.h * (fy === undefined ? 0.5 : fy));
  u.tap = async (re, cls) => { const c = await u.find(re, cls || /Button/); if (!c) { h.log('NOT FOUND', String(re)); return false; } await u.tapC(c); return true; };
  // the screen in short: its buttons, checks and list rows with their size in CSS px
  u.sizes = async () => {
    const d = await u.dump(), s = await u.css();
    return d.filter((c) => /Button|Check|List|Edit|Slider|Scroll|Shortcut|Key/.test(c.cls) && c.w > 0 && c.h > 0)
      .map((c) => c.cls + ' "' + c.name.slice(0, 18) + '" ' + Math.round(c.w * s.w) + 'x' + Math.round(c.h * s.h));
  };
  return u;
}
