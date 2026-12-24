// autocolobot duel page: the free-fly camera (Tab takes the camera from the director, Tab gives it back) and the
// follow camera (click a unit, or N: the camera stays on it and orbits it).
//
// Watch-only: the engine drops every input event on this page (COLOBOT_INPUT=0, app.cpp), and this script only
// moves the view through the capture hook acweb_camera (a pinned script camera, drawn-only). The simulation never
// sees it: a seed plays the same duel whatever the camera does.
//
//   keyboard  Tab toggle · W A S D / arrows move along the view · Q / Shift down, E / Space up · F next fight · ? help
//   mouse     drag to look · click to capture the pointer (Esc frees it) · wheel = fly speed
//   gamepad   left stick move · right stick look · LT down, RT up · A toggle · Y fight · LB / RB speed
//   touch     one finger look · two fingers dragged move · pinch = forward / back (follow: closer / further) ·
//             double-tap toggle · tap a unit = follow it
//   follow    click / tap a unit, N / B next / previous unit (pad: X, then LB / RB) · look input orbits · wheel, W / S,
//             triggers zoom · C = ride behind it · Esc (pad B) = free camera from where it is · Tab = automatic
//
// Fly speed, follow distance and "the controls panel has been shown" are kept in localStorage (acweb.cam); without
// storage everything works, it just starts from the defaults.
//
// Engine exports used (level/robotmain.cpp; metres): _acweb_camera_get (-> Module.acwebCam), _acweb_camera,
// _acweb_camera_handback, _acweb_ground, _acweb_raydist, _acweb_bounds, _acweb_fights (-> Module.acwebFights),
// _acweb_units (-> Module.acwebUnits, with each unit's place on the screen), _acweb_unit(id) (-> Module.acwebUnit),
// _acweb_deepview (how far the view reaches).
// Engine axes: left-handed, y up. yaw 0 looks along +z, a growing yaw turns right (towards +x).
'use strict';
window.AcCam = function (opts) {
  const canvas = opts.canvas, stage = opts.stage;
  const M = function () { return opts.module(); };
  const cfg = Object.assign({
    speed: 22,            // m per real second (the wheel and LB/RB change it)
    speedMin: 3, speedMax: 240,
    accelTau: 0.12,       // s: how fast the velocity follows the keys / the stick
    mouseSens: 0.0026,    // rad per pixel
    touchSens: 0.0045,
    padYaw: 2.4, padPitch: 1.6,   // rad/s at full deflection
    deadZone: 0.18,
    minHeight: 1.6,       // m above the ground or the water
    ceiling: 220,         // m; opts.ceiling() overrides it (the page: lower where the stock sky is drawn)
    edge: 6,              // m kept from the terrain's edge; opts.edge() overrides it
    pitchMax: 1.45,       // rad (83 degrees)
    helpMs: 9000,
    followDist: 9,        // m from a followed bot (a building: x 2.4); the wheel changes it
    followMin: 4, followMax: 110,
    viewAuto: 600,        // m: how far the director's shots see (duelcam.cpp)
    viewFree: 1300,       // m: how far the free / follow camera sees (the map is 800 m square: all of it from a
                          // corner); opts.viewDist() overrides it (the page: less on the phone's quality rungs)
    padDebug: false,      // ?paddebug=1: show what the gamepad reports
    storageKey: 'acweb.cam',
  }, opts.config || {});

  const st = {
    mode: 'auto',                    // 'auto' (the director), 'free' or 'follow'
    follow: null,                    // the followed unit: { id, name, team, type, mobile, shield }
    followDist: cfg.followDist, follows: 0, stored: null, helpSeen: false, padLayout: null,
    pos: [0, 0, 0], vel: [0, 0, 0], yaw: 0, pitch: 0, focusDist: 30,
    speed: cfg.speed, locked: false, pad: null, padMapping: null, touch: false,
    toggles: 0, focuses: 0, frames: 0, helpShown: false, keysSeen: false,
  };
  const keys = new Set();
  let look = [0, 0];                 // pending mouse / touch look, radians
  let bounds = 0, last = 0, anim = null, lastFocus = { t: -1e9, i: 0 };
  let ready = false, view = 0;       // view: the view distance in use, m (0 = not set yet)
  let fol = null;                    // the follow camera's orbit: { id, lift, scale, tgt, yaw, pitch, blend, goneAt }
  const TEAM = { 1: ['Blue', '#7af'], 2: ['Red', '#f77'] };

  // ---- what is remembered between visits (never needed: a browser without storage just starts from the defaults)
  let saveTimer = null;
  (function () {
    try {
      const o = JSON.parse(localStorage.getItem(cfg.storageKey) || 'null');
      if (o && typeof o === 'object') {
        if (isFinite(o.speed) && o.speed > 0) st.speed = Math.min(cfg.speedMax, Math.max(cfg.speedMin, Number(o.speed)));
        if (isFinite(o.followDist) && o.followDist > 0) st.followDist = Math.min(cfg.followMax, Math.max(cfg.followMin, Number(o.followDist)));
        st.helpSeen = o.helpSeen === true;
        st.stored = true;
      }
    } catch (e) { st.stored = false; }
  })();
  function save() {
    clearTimeout(saveTimer);
    saveTimer = setTimeout(function () {
      try {
        localStorage.setItem(cfg.storageKey, JSON.stringify({ speed: Math.round(st.speed * 100) / 100,
          followDist: Math.round(st.followDist * 100) / 100, helpSeen: st.helpSeen }));
        st.stored = true;
      } catch (e) { st.stored = false; }
    }, 300);
  }

  // ---- overlay: a chip (which camera) and the controls panel -------------------------------------------------
  const css = document.createElement('style');
  css.textContent =
    '#camChip{position:absolute;left:10px;top:calc(10px + var(--ovTop,0px));z-index:5;display:none;padding:4px 11px;border-radius:13px;' +
    'background:rgba(0,0,0,.55);color:#eee;font:13px sans-serif;pointer-events:none;border:1px solid rgba(255,255,255,.25);' +
    'max-width:calc(100% - 20px);box-sizing:border-box;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}' +
    '#stage.camon #hint{top:calc(44px + var(--ovTop,0px))}' +
    '#sndHint:not(.hidden)~#camHelp,#sndHint:not(.hidden)~#camPad{bottom:56px}' +
    '#camChip.shown{display:block}#camChip b{color:#fd6}' +
    '#camHelp{position:absolute;right:12px;bottom:12px;z-index:5;display:none;padding:10px 16px 11px;border-radius:8px;' +
    'background:rgba(0,0,0,.68);color:#eee;font:13px/1.55 sans-serif;pointer-events:none;transition:opacity .7s;' +
    'max-width:min(430px,calc(100% - 24px));box-sizing:border-box}' +
    '#camHelp.shown{display:block}#camHelp.fade{opacity:0}' +
    '#camHelp h4{margin:0 0 4px;font:bold 14px sans-serif;color:#fd6}' +
    '#camHelp table{border-collapse:collapse}#camHelp td{padding:0 0 0 0;vertical-align:top}' +
    '#camHelp td:first-child{color:#9cf;white-space:nowrap;padding-right:12px}' +
    '#camHelp .sec td{padding-top:5px}#camHelp small{display:block;margin-top:5px;color:#aaa;font-size:12px}' +
    '#camHelp small.rules{max-width:420px;color:#ccc;border-top:1px solid rgba(255,255,255,.2);padding-top:5px}#camHelp small.rules b{color:#fd6}' +
    '#camChip i.bar{display:inline-block;width:46px;height:6px;margin:0 2px 1px 6px;border-radius:3px;background:rgba(255,255,255,.22);vertical-align:middle;overflow:hidden}' +
    '#camChip i.bar i{display:block;height:100%;background:#7d7}' +
    '#camPad{position:absolute;left:10px;bottom:10px;z-index:5;padding:6px 10px;border-radius:6px;background:rgba(0,0,0,.7);' +
    'color:#cfc;font:11px/1.4 monospace;pointer-events:none;white-space:pre;max-width:calc(100% - 20px);overflow:hidden}' +
    '#canvas.camfree{cursor:grab;touch-action:none}#canvas.camdrag{cursor:grabbing}#canvas.camtouch{touch-action:none}';
  document.head.appendChild(css);
  const chip = document.createElement('div');
  chip.id = 'camChip';
  const help = document.createElement('div');
  help.id = 'camHelp';
  stage.appendChild(chip);
  stage.appendChild(help);
  let helpTimer = null;

  function helpHtml() {
    const free = st.mode === 'free', fl = st.mode === 'follow';
    const rows = [];
    // a phone (touch, no key pressed, no pad): only what fingers can do
    const fingers = st.touch && !st.keysSeen && !st.pad;
    const row0 = function (k, v, sec) { rows.push('<tr' + (sec ? ' class="sec"' : '') + '><td>' + k + '</td><td>' + v + '</td></tr>'); };
    const row = function (k, v, sec) { if (!fingers) row0(k, v, sec); };
    row('Tab', st.mode !== 'auto' ? 'back to the automatic camera' : 'fly the camera yourself');
    if (fl) {
      row('Mouse', 'drag to orbit &middot; wheel = closer / further &middot; click another unit');
      row('W / S &middot; A / D', 'closer / further &middot; orbit');
      row('Q / Shift &middot; E / Space', 'lower &middot; higher');
      row('N &middot; B', 'next &middot; previous unit');
      row('C', 'ride behind it (again: a free orbit)');
      row('Esc', 'let go: fly on from here');
    } else {
      row('W A S D / arrows', 'fly (along the view)');
      row('Q / Shift &middot; E / Space', 'down &middot; up');
      row('Mouse', 'drag to look &middot; click = capture (Esc frees) &middot; wheel = speed');
      row('F', 'jump to the nearest fight (again: the next one)');
      row('Click a unit &middot; N', 'follow it &middot; follow the unit in view');
    }
    if (opts.gameSpeed) row('&minus; &middot; +', 'the duel slower (slow motion) &middot; faster');
    if (st.pad) {
      const lay = st.padLayout || {};
      row('Gamepad', fl ? 'right stick orbit &middot; left stick / triggers = closer, further' : 'left stick fly &middot; right stick look', true);
      if (!fl) row('LT / RT', 'down &middot; up');
      row('A &middot; X &middot; Y', 'take or give back the camera &middot; follow a unit &middot; fight');
      row('LB / RB &middot; B', fl ? 'previous / next unit &middot; let go' : 'speed');
      if (lay.std) row('D-pad', (fl ? 'left / right: units &middot; ' : '') + 'down / up: the duel slower / faster');
      if (!lay.std) row('', lay.look ? 'this pad has no standard layout: sticks and triggers are a guess' :
        'this pad has no standard layout: move the right stick and press a trigger once, so they can be told apart');
    } else {
      row('Gamepad', 'press a button on it to use it (A = take the camera)', true);
    }
    if (fingers) {
      row0('One finger', fl ? 'orbit the unit' : 'look around');
      row0('Pinch', fl ? 'closer &middot; further' : 'fly forward &middot; back');
      row0('Two fingers, dragged', fl ? 'closer / further &middot; orbit' : 'fly: forward / back &middot; sideways');
      row0('Tap a unit', fl ? 'follow that one' : 'follow it');
      row0('Double-tap', st.mode !== 'auto' ? 'back to the automatic camera' : 'fly the camera yourself');
    } else if (st.touch) row('Touch', (fl ? 'one finger orbit &middot; pinch = closer / further' : 'one finger look &middot; two fingers dragged fly &middot; pinch = forward / back') +
      ' &middot; tap a unit = follow &middot; double-tap = take / give back', true);
    return '<h4>' + (fl ? 'Following a unit' : free ? 'Free camera' : 'Camera: automatic') + '</h4><table>' + rows.join('') +
      '</table><small>' + (fingers ? '' : '? shows this again &middot; ') + 'the duel plays the same whatever you do</small>' +
      (opts.rules ? '<small class="rules"><b>The rules.</b> ' + opts.rules + '</small>' : '');
  }
  function showHelp(ms) {
    clearTimeout(helpTimer);
    help.innerHTML = helpHtml();
    help.classList.remove('fade');
    help.classList.add('shown');
    st.helpShown = true;
    if (!st.helpSeen) { st.helpSeen = true; save(); }
    helpTimer = setTimeout(hideHelp, ms || cfg.helpMs);
  }
  function hideHelp(now) {
    clearTimeout(helpTimer);
    if (!st.helpShown) return;
    st.helpShown = false;
    if (now === true) { help.classList.remove('shown', 'fade'); return; }
    help.classList.add('fade');
    helpTimer = setTimeout(function () { help.classList.remove('shown', 'fade'); }, 750);
  }
  let chipHtml = null;
  function showChip() {
    const free = st.mode !== 'auto', f = st.mode === 'follow' ? st.follow : null;
    const fingers = st.touch && !st.keysSeen && !st.pad;
    const back = (fingers ? 'double-tap' : (st.pad ? 'Tab / A' : 'Tab')) + ': automatic';
    let html = '';
    if (f) {
      const t = TEAM[f.team] || ['', '#fd6'];
      const sh = f.shield >= 0 ? '<i class="bar"><i style="width:' + Math.round(Math.max(0, Math.min(1, f.shield)) * 20) * 5 + '%"></i></i>' : '';
      html = (f.ride ? 'Riding behind' : 'Following') + ' <b style="color:' + t[1] + '">' + (t[0] ? t[0] + ' ' : '') + f.name + '</b>' + sh + (f.gone ? ' &middot; gone' : '') +
        (fingers ? '' : ' &middot; ' + (st.pad ? 'N / RB' : 'N') + ': next &middot; ' + (st.pad ? 'Esc / B' : 'Esc') + ': let go') + ' &middot; ' + back;
    } else if (free) {
      html = '<b>Free camera</b> &middot; ' + back + (fingers ? '' : ' &middot; ?: controls');
    }
    if (html !== chipHtml) { chip.innerHTML = chipHtml = html; }
    chip.classList.toggle('shown', free);
    stage.classList.toggle('camon', free);      // the page's hints go under the chip
    canvas.classList.toggle('camfree', free);
    if (opts.onMode && showChip.mode !== st.mode) { showChip.mode = st.mode; opts.onMode(st.mode); }
  }
  const hint = function (text, ms) { if (opts.hint) opts.hint(text, ms || 2500); };

  // ---- the camera -------------------------------------------------------------------------------------------
  const dirOf = function (yaw, pitch) { const c = Math.cos(pitch); return [Math.sin(yaw) * c, Math.sin(pitch), Math.cos(yaw) * c]; };
  const clamp = function (v, a, b) { return Math.min(b, Math.max(a, v)); };
  function engineOk() {
    const m = M();
    return !!(m && m._acweb_camera && m._acweb_camera_get && opts.running());
  }
  // Keep the eye above the ground and the water (also a little to each side: the near plane), under the ceiling
  // and inside the terrain. A camera taken over outside a limit is not snapped back: it just can't go further out.
  function confine(prev) {
    const m = M(), p = st.pos;
    const lim = Math.max(10, bounds - ((opts.edge && opts.edge()) || cfg.edge));
    for (const i of [0, 2]) {
      const max = Math.max(lim, Math.abs(prev[i]));
      if (Math.abs(p[i]) > max) { p[i] = Math.sign(p[i]) * max; st.vel[i] = 0; }
    }
    // a camera above the ceiling (taken over there, or the ceiling came down) sinks to it, 45 m/s
    const ceil = (opts.ceiling && opts.ceiling()) || cfg.ceiling;
    const top = Math.max(ceil, prev[1] - 45 * (confine.dt || 0));
    if (p[1] > top) { p[1] = top; st.vel[1] = Math.min(0, st.vel[1]); }
    let g = m._acweb_ground(p[0], p[2]);
    for (const o of [[1.5, 0], [-1.5, 0], [0, 1.5], [0, -1.5]]) g = Math.max(g, m._acweb_ground(p[0] + o[0], p[2] + o[1]));
    if (p[1] < g + cfg.minHeight) { p[1] = g + cfg.minHeight; st.vel[1] = Math.max(0, st.vel[1]); }
  }
  function push() {
    const d = dirOf(st.yaw, st.pitch), p = st.pos, f = st.focusDist;
    M()._acweb_camera(1, p[0], p[1], p[2], p[0] + d[0] * f, p[1] + d[1] * f, p[2] + d[2] * f);
  }
  // Take the view the engine is drawing (the director's) as the camera's own: no jump at the take-over.
  function takeOver() {
    const m = M();
    m._acweb_camera_get();
    const c = m.acwebCam;
    if (!c) return false;
    const d = [c[3] - c[0], c[4] - c[1], c[5] - c[2]];
    const len = Math.hypot(d[0], d[1], d[2]) || 1;
    st.pos = [c[0], c[1], c[2]];
    st.vel = [0, 0, 0];
    st.yaw = Math.atan2(d[0], d[2]);
    st.pitch = clamp(Math.asin(clamp(d[1] / len, -1, 1)), -cfg.pitchMax, cfg.pitchMax);
    st.focusDist = len;
    bounds = m._acweb_bounds();
    look = [0, 0];
    anim = null;
    st.toggles++;
    st.start = { eye: c.slice(0, 3), look: c.slice(3, 6) };
    m._acweb_camera(1, c[0], c[1], c[2], c[3], c[4], c[5]);   // this frame: exactly the director's view
    if (document.activeElement && document.activeElement !== canvas && document.activeElement.blur) document.activeElement.blur();
    return true;
  }
  // The controls panel comes by itself only until it has been seen once (remembered); after that a one-line hint.
  function greet(text) {
    if (!st.helpSeen) showHelp();
    else { if (st.helpShown) help.innerHTML = helpHtml(); if (text) hint(text + ' \u00b7 ?: controls', 2600); }
  }
  function enter() {
    if (st.mode !== 'auto' || !engineOk()) return false;
    if (!takeOver()) return false;
    st.mode = 'free';
    showChip();
    greet('Free camera');
    return true;
  }
  function leave() {
    if (st.mode === 'auto') return false;
    st.mode = 'auto';
    st.follow = null; fol = null;
    st.toggles++;
    anim = null;
    keys.clear();
    if (document.pointerLockElement === canvas) document.exitPointerLock();
    const m = M();
    if (m && m._acweb_camera_handback) m._acweb_camera_handback();
    canvas.classList.remove('camdrag');
    showChip();
    hideHelp();
    hint('Automatic camera', 1800);
    return true;
  }
  function toggle() { return st.mode !== 'auto' ? leave() : enter(); }

  // ---- follow a unit: the camera orbits it at a distance; look input turns the orbit, the wheel zooms -----------
  const unitName = function (u) {
    const n = String(u[10] || 'Unit').replace(/([a-z])([A-Z])/g, '$1 $2');
    return n.charAt(0) + n.slice(1).toLowerCase();
  };
  function unitList() {
    const m = M();
    if (!m._acweb_units) return [];
    m._acweb_units();
    return m.acwebUnits || [];
  }
  // The unit under a point of the page (client px), forgiving: a small or far unit takes a click near it.
  function pickAt(x, y) {
    if (!engineOk()) return null;
    const r = canvas.getBoundingClientRect();
    let best = null, bestK = 1;
    for (const u of unitList()) {
      if (u[8] <= 0) continue;
      const d = Math.hypot(r.left + u[6] * r.width - x, r.top + u[7] * r.height - y);
      const tol = clamp(r.height * (u[11] ? 2.2 : 5) / u[8], u[11] ? 26 : 30, u[11] ? 90 : 150);
      const k = d / tol + (u[11] ? 0 : 0.25);     // a bot in front of a building wins
      if (d < tol && k < bestK) { bestK = k; best = u; }
    }
    return best;
  }
  function follow(u) {
    if (!u || !engineOk()) return false;
    const m = M();
    if (!m._acweb_unit) return false;
    if (st.mode === 'auto' && !takeOver()) return false;
    const d = dirOf(st.yaw, st.pitch), mobile = !!u[11];
    anim = null;
    st.vel = [0, 0, 0];
    const ride = !!(fol && fol.ride) && mobile;      // riding stays on when the unit changes
    fol = { id: u[0], lift: mobile ? 0.6 : 1.6, scale: mobile ? 1 : 2.4, tgt: null, yaw: st.yaw, pitch: clamp(st.pitch, -0.95, -0.2), goneAt: 0,
            ride: ride, rideOff: 0,
            blend: { t: 0, len: 0.75, eye: st.pos.slice(), look: [st.pos[0] + d[0] * st.focusDist, st.pos[1] + d[1] * st.focusDist, st.pos[2] + d[2] * st.focusDist] } };
    st.follow = { id: u[0], name: unitName(u), team: u[2], type: u[1], mobile: mobile, shield: u[9], gone: false, ride: ride };
    st.mode = 'follow';
    st.follows++;
    showChip();
    greet('');        // the chip says who is followed
    return true;
  }
  // N / B, the pad's X, LB / RB: from a free or automatic view the unit nearest the middle of the screen; while
  // following, the next / previous one (bots, Blue first).
  function followNext(dir) {
    if (!engineOk()) return false;
    let list = unitList();
    const bots = list.filter(function (u) { return u[11]; });
    if (bots.length) list = bots;
    if (!list.length) { hint('No unit to follow'); return false; }
    list.sort(function (a, b) { return a[2] - b[2] || a[0] - b[0]; });
    let u;
    if (st.mode === 'follow' && fol) {
      const i = list.findIndex(function (x) { return x[0] === fol.id; });
      u = list[i < 0 ? 0 : (i + (dir || 1) + list.length) % list.length];
    } else {
      const score = function (x) { return (x[8] > 0 && x[6] >= 0 && x[6] <= 1 && x[7] >= 0 && x[7] <= 1) ? Math.hypot(x[6] - 0.5, x[7] - 0.5) : 9 + Math.abs(x[8]); };
      u = list.reduce(function (a, b) { return score(b) < score(a) ? b : a; });
    }
    return follow(u);
  }
  // Let go of the unit: fly on from where the camera is.
  function toFree() {
    if (st.mode !== 'follow') return false;
    st.mode = 'free';
    st.follow = null; fol = null;
    st.vel = [0, 0, 0];
    showChip();
    if (st.helpShown) help.innerHTML = helpHtml();
    hint('Free camera', 1500);
    return true;
  }
  // C: ride behind the unit (the orbit turns with it; look input then looks around from there), or orbit freely.
  function ride(on) {
    if (st.mode !== 'follow' || !fol || !st.follow.mobile) return false;
    fol.ride = on === undefined ? !fol.ride : !!on;
    fol.rideOff = 0;
    st.follow.ride = fol.ride;
    showChip();
    hint(fol.ride ? 'Riding behind it \u00b7 C: free orbit' : 'Free orbit', 1800);
    return true;
  }
  function setFollowDist(v) {
    st.followDist = clamp(v, cfg.followMin, cfg.followMax);
    save();
  }
  function followFrame(m, dt, now, orbit, zoom, lift) {
    m._acweb_unit(fol.id);
    const u = m.acwebUnit, f = st.follow;
    if (u) {
      const t = [u[0], u[1] + fol.lift, u[2]];
      if (!fol.tgt) fol.tgt = t;
      else { const a = 1 - Math.exp(-dt / 0.06); for (let i = 0; i < 3; i++) fol.tgt[i] += (t[i] - fol.tgt[i]) * a; }
      if (Math.abs(u[3] - f.shield) > 0.004) { f.shield = u[3]; showChip(); }
    } else if (!fol.goneAt) {
      fol.goneAt = now;
      f.gone = true;
      showChip();
      hint(((TEAM[f.team] || [''])[0] + ' ' + f.name).trim() + ' is gone', 2200);
    }
    if (!fol.tgt || (fol.goneAt && now - fol.goneAt > 2400)) { toFree(); return; }
    if (fol.ride && u) {
      // behind the unit: the heading plus what the look input has added, eased (a turning bot doesn't whip the view)
      fol.rideOff = Math.atan2(Math.sin(fol.rideOff + orbit[0]), Math.cos(fol.rideOff + orbit[0]));
      const want = u[4] + fol.rideOff;
      fol.yaw += Math.atan2(Math.sin(want - fol.yaw), Math.cos(want - fol.yaw)) * (1 - Math.exp(-dt / 0.35));
    } else fol.yaw += orbit[0];
    fol.pitch = clamp(fol.pitch + orbit[1] - lift * 1.1 * dt, -cfg.pitchMax, 0.45);
    if (zoom) setFollowDist(st.followDist * Math.exp(-zoom * 1.7 * dt));
    const dist = st.followDist * fol.scale;
    const d = dirOf(fol.yaw, fol.pitch), t = fol.tgt;
    let eye = [t[0] - d[0] * dist, t[1] - d[1] * dist, t[2] - d[2] * dist], lk = t;
    const g = m._acweb_ground(eye[0], eye[2]) + 1.0;
    const ceil = (opts.ceiling && opts.ceiling()) || cfg.ceiling;
    if (eye[1] > ceil) eye[1] = ceil;
    if (eye[1] < g) eye[1] = g;
    if (fol.blend) {
      const b = fol.blend;
      b.t = Math.min(1, b.t + dt / b.len);
      const s = b.t * b.t * (3 - 2 * b.t);
      eye = eye.map(function (v, i) { return b.eye[i] + (v - b.eye[i]) * s; });
      lk = t.map(function (v, i) { return b.look[i] + (v - b.look[i]) * s; });
      if (b.t >= 1) fol.blend = null;
    }
    // keep the free camera's own numbers on this view, so letting go continues from it
    const v = [lk[0] - eye[0], lk[1] - eye[1], lk[2] - eye[2]], len = Math.hypot(v[0], v[1], v[2]) || 1;
    st.pos = eye;
    st.yaw = Math.atan2(v[0], v[2]);
    st.pitch = clamp(Math.asin(clamp(v[1] / len, -1, 1)), -cfg.pitchMax, cfg.pitchMax);
    st.focusDist = len;
    m._acweb_camera(1, eye[0], eye[1], eye[2], lk[0], lk[1], lk[2]);
  }

  // F: fly to the nearest fight, seen from the side the camera is on; pressed again soon after, the next one.
  function focus() {
    if (st.mode !== 'free' || !engineOk()) return false;
    const m = M(), now = performance.now();
    const from = anim ? anim.to.pos : st.pos;
    m._acweb_fights(from[0], from[1], from[2]);
    const list = m.acwebFights || [];
    if (!list.length) { hint('Nothing to focus on'); return false; }
    const i = (now - lastFocus.t < 6000) ? (lastFocus.i + 1) % list.length : 0;
    lastFocus = { t: now, i: i };
    const f = list[i];
    const dist = clamp(16 + 0.8 * f[3], 20, 70), pitch = -0.38;
    const d = dirOf(st.yaw, pitch);
    const to = [f[0] - d[0] * dist, f[1] + 1.5 - d[1] * dist, f[2] - d[2] * dist];
    const g = m._acweb_ground(to[0], to[2]) + cfg.minHeight + 1;
    if (to[1] < g) to[1] = g;
    const travel = Math.hypot(to[0] - st.pos[0], to[1] - st.pos[1], to[2] - st.pos[2]);
    // look at the fight from where the eye ends up (the ground may have lifted it)
    const toPitch = clamp(Math.atan2(f[1] + 1.5 - to[1], Math.hypot(f[0] - to[0], f[2] - to[2])), -cfg.pitchMax, cfg.pitchMax);
    anim = { t: 0, len: clamp(0.35 + travel / 260, 0.45, 1.3), from: { pos: st.pos.slice(), pitch: st.pitch, dist: st.focusDist },
             to: { pos: to, pitch: toPitch, dist: Math.hypot(f[0] - to[0], f[1] + 1.5 - to[1], f[2] - to[2]) } };
    st.vel = [0, 0, 0];
    st.focuses++;
    st.lastFight = f;
    hint(f[3] > 0 ? (list.length > 1 ? 'Fight ' + (i + 1) + ' of ' + list.length : 'The fight') : 'No fight right now: the unit to watch', 1800);
    return true;
  }
  function setSpeed(v, quiet) {
    st.speed = clamp(v, cfg.speedMin, cfg.speedMax);
    save();
    if (!quiet) hint('Fly speed: ' + (st.speed < 10 ? st.speed.toFixed(1) : Math.round(st.speed)) + ' m/s', 1200);
  }

  // ---- gamepad ----------------------------------------------------------------------------------------------
  // One pad drives the camera: the one a button was last pressed on (or whose left stick was pushed from rest). A
  // device that only reports odd resting values (some keyboards and mice show up as gamepads) never takes over.
  // mapping "standard": the W3C layout. Anything else is handled conservatively: the left stick (axes 0 / 1) and
  // the buttons work at once; the other axes are used only once they have shown what they are. A stick rests at
  // 0, a trigger axis rests at -1 (and reads 0 until first touched), a hat only ever reads -1 / 0 / 1. From that:
  // triggers on 2 / 5 -> right stick 3 / 4 (Linux raw xpad / DualShock); triggers on 3 / 4 -> right stick 2 / 5
  // (Windows DirectInput); sticks on 2 / 3 and nothing on 4 -> right stick 2 / 3 with buttons 6 / 7 as triggers.
  const padInfo = {};      // per pad index: { prev: buttons down last frame, ax: [per axis], rested, layout }
  let activePad = null;
  function dead(x, y) {
    const r = Math.hypot(x, y);
    if (r < cfg.deadZone) return [0, 0];
    const k = Math.min(1, (r - cfg.deadZone) / (1 - cfg.deadZone)) / r;
    return [x * k, y * k];
  }
  const fin = function (v) { return typeof v === 'number' && isFinite(v) ? clamp(v, -1, 1) : 0; };
  function learnAxes(p, info, dt) {
    for (let i = 2; i < p.axes.length && i < 8; i++) {
      const v = fin(p.axes[i]);
      const a = info.ax[i] = info.ax[i] || { first: v, changed: false, low: 0, mid: 0, analog: false };
      if (v !== a.first) a.changed = true;
      if (!a.changed && a.first === 0) continue;                   // untouched: nothing known yet
      if (v <= -0.9) a.low += dt; else if (Math.abs(v) < 0.25) a.mid += dt;
      if (Math.abs(v) > 0.03 && Math.abs(Math.abs(v) - 1) > 0.03) a.analog = true;
    }
  }
  function padLayout(p, info) {
    if (p.mapping === 'standard') return { std: true, look: [2, 3], name: 'standard' };
    const trig = function (i) { const a = info.ax[i]; return !!a && a.low > 1.0 && a.low > 2 * a.mid; };
    const stick = function (i) { const a = info.ax[i]; return !!a && a.analog && a.mid > 0.5 && a.mid >= a.low; };
    if ((trig(3) || trig(4)) && p.axes.length >= 6) return { std: false, look: [2, 5], lt: 3, rt: 4, name: 'guess: sticks 0/1 + 2/5, triggers 3/4' };
    if ((trig(2) || trig(5)) && p.axes.length >= 6) return { std: false, look: [3, 4], lt: 2, rt: 5, name: 'guess: sticks 0/1 + 3/4, triggers 2/5' };
    if (stick(3) && stick(4) && !stick(2)) return { std: false, look: [3, 4], lt: 2, rt: 5, name: 'guess: sticks 0/1 + 3/4, triggers 2/5' };
    if (stick(2) && stick(3) && !stick(4)) return { std: false, look: [2, 3], ltB: 6, rtB: 7, name: 'guess: sticks 0/1 + 2/3, trigger buttons 6/7' };
    return { std: false, look: null, name: 'not standard: left stick and buttons only so far' };
  }
  let padDbg = null;
  function readPads(dt) {
    const out = { move: [0, 0], look: [0, 0], up: 0, any: false };
    let pads = [];
    try { pads = navigator.getGamepads ? navigator.getGamepads() : []; } catch (e) { pads = []; }
    let act = null;
    for (const p of pads || []) {
      if (!p || !p.connected || !p.buttons || !p.axes) continue;
      const info = padInfo[p.index] = padInfo[p.index] || { prev: [], ax: [], rested: false, id: p.id };
      if (info.id !== p.id) { info.prev = []; info.ax = []; info.rested = false; info.id = p.id; }   // another pad in this slot
      const down = [];
      for (let i = 0; i < p.buttons.length; i++) { const x = p.buttons[i]; down.push(!!(x && (x.pressed || x.value > 0.5))); }
      info.edge = down.map(function (d, i) { return d && !info.prev[i]; });
      info.prev = down;
      const r = Math.hypot(fin(p.axes[0]), fin(p.axes[1]));
      if (r < 0.12) info.rested = true;
      learnAxes(p, info, dt);
      // digital buttons only (a trigger's analog button rests anywhere on a worn pad)
      const pressed = info.edge.some(function (e, i) { return e && !(p.mapping === 'standard' && (i === 6 || i === 7)); });
      if (pressed || (activePad === null && info.rested && r > 0.6)) activePad = p.index;
      if (activePad === p.index) act = p;
    }
    if (activePad !== null && !act) activePad = null;                 // unplugged
    if (act) {
      const p = act, info = padInfo[p.index], a = p.axes;
      const lay = padLayout(p, info);
      const b = function (i) { const x = p.buttons[i]; return x ? fin(x.value || (x.pressed ? 1 : 0)) : 0; };
      const ls = dead(fin(a[0]), fin(a[1]));
      const rs = lay.look ? dead(fin(a[lay.look[0]]), fin(a[lay.look[1]])) : [0, 0];
      let lt = 0, rt = 0;
      if (lay.std) { lt = b(6); rt = b(7); }
      else if (lay.lt !== undefined) {
        // an untouched trigger axis reads 0 (= half pressed): it counts once it has moved
        const A = info.ax[lay.lt], B = info.ax[lay.rt];
        lt = A && (A.changed || A.first !== 0) ? (fin(a[lay.lt]) + 1) / 2 : 0;
        rt = B && (B.changed || B.first !== 0) ? (fin(a[lay.rt]) + 1) / 2 : 0;
      } else if (lay.ltB !== undefined) { lt = b(lay.ltB); rt = b(lay.rtB); }
      lt = lt > 0.08 ? lt : 0; rt = rt > 0.08 ? rt : 0;
      out.move = [ls[0], -ls[1]];
      out.look = [rs[0], -rs[1]];
      out.up = rt - lt;
      out.any = true;
      // A (0) take / give back · B (1) let go of the unit · X (2) follow · Y (3) fight · LB / RB (4 / 5) speed, or
      // previous / next unit · Start (9, standard only) the panel · d-pad left / right (14 / 15, standard only) units
      const hit = function (i) { return !!info.edge[i]; };
      if (lay.std && opts.gameSpeed && (hit(12) || hit(13))) opts.gameSpeed(hit(12) ? 1 : -1);
      if (hit(0)) toggle();
      else if (st.mode !== 'auto') {
        const fl = st.mode === 'follow';
        if (hit(1) && fl) toFree();
        else if (hit(2)) followNext(1);
        else if (hit(3)) { if (fl) toFree(); focus(); }
        else if (hit(4)) { if (fl) followNext(-1); else setSpeed(st.speed / 1.5); }
        else if (hit(5)) { if (fl) followNext(1); else setSpeed(st.speed * 1.5); }
        else if (lay.std && hit(9)) { if (st.helpShown) hideHelp(); else showHelp(); }
        else if (lay.std && fl && hit(14)) followNext(-1);
        else if (lay.std && fl && hit(15)) followNext(1);
      }
      if (!st.padLayout || st.padLayout.name !== lay.name) {
        st.padLayout = lay;
        if (st.helpShown) help.innerHTML = helpHtml();
      }
    }
    const id = act ? (act.id || 'gamepad') : null;
    if (id !== st.pad) {
      const first = !st.pad && id;
      st.pad = id;
      st.padMapping = act ? (act.mapping || 'none') : null;
      if (!act) st.padLayout = null;
      if (first && ready) hint('Gamepad ready: A ' + (st.mode !== 'auto' ? 'gives the camera back' : 'takes the camera') +
        (st.padLayout && !st.padLayout.std ? ' (not a standard layout: ? shows what works)' : ''), 4500);
      if (st.helpShown) help.innerHTML = helpHtml();
      showChip();
    }
    if (cfg.padDebug) {
      if (!padDbg) { padDbg = document.createElement('div'); padDbg.id = 'camPad'; stage.appendChild(padDbg); }
      let t = '';
      for (const p of pads || []) {
        if (!p || !p.connected) continue;
        const dn = [];
        for (let i = 0; i < p.buttons.length; i++) if (p.buttons[i] && (p.buttons[i].pressed || p.buttons[i].value > 0.1)) dn.push(i + (p.buttons[i].value < 1 ? ':' + p.buttons[i].value.toFixed(2) : ''));
        t += (p.index === activePad ? '> ' : '  ') + '#' + p.index + ' ' + String(p.id).slice(0, 60) + '\n    mapping "' + p.mapping + '"' +
          (p.index === activePad && st.padLayout ? ' \u00b7 ' + st.padLayout.name : '') +
          '\n    axes ' + Array.prototype.map.call(p.axes, function (v) { return (v >= 0 ? ' ' : '') + Number(v).toFixed(2); }).join(' ') +
          '\n    buttons down: ' + (dn.join(' ') || '-') + '\n';
      }
      t = t || 'No gamepad yet: press a button on it';
      if (padDbg.textContent !== t) padDbg.textContent = t;
    }
    return out;
  }

  // ---- touch: one finger looks, two fingers fly (a drag from where they landed = a stick) ----------------------
  const touches = new Map();
  let twoStart = null, lastTap = null, tapPick = null;
  // A pinch: the two fingers' distance, from where it was when the second one landed. It counts once it has changed
  // by 8 % (two fingers dragged together never keep their distance exactly); from then on every change is taken:
  // following, the distance to the unit; flying, metres along the view (dolly, applied in the next frame).
  let pinch = null, dolly = 0;
  function twoDist() {
    const t = Array.from(touches.values());
    return t.length === 2 ? Math.max(8, Math.hypot(t[0].x - t[1].x, t[0].y - t[1].y)) : 0;
  }
  function pinchMove() {
    const d = twoDist();
    if (!pinch || !d) return;
    if (!pinch.on) {
      if (Math.abs(Math.log(d / pinch.d0)) < 0.08) return;
      pinch.on = true; pinch.d = d;
      return;
    }
    const k = Math.log(d / pinch.d);
    pinch.d = d;
    if (st.mode === 'follow') setFollowDist(st.followDist * Math.exp(-k * 1.3));
    else if (st.mode === 'free') dolly += k * clamp(st.speed * 1.6, 16, 90);
  }
  function touchMove() {
    if (touches.size < 2 || !twoStart) return [0, 0];
    let cx = 0, cy = 0;
    touches.forEach(function (t) { cx += t.x; cy += t.y; });
    cx /= touches.size; cy /= touches.size;
    const v = dead((cx - twoStart[0]) / 90, (cy - twoStart[1]) / 90);
    return [clamp(v[0], -1, 1), clamp(-v[1], -1, 1)];
  }

  // ---- input events -----------------------------------------------------------------------------------------
  const MOVE = { KeyW: 1, KeyS: 1, KeyA: 1, KeyD: 1, ArrowUp: 1, ArrowDown: 1, ArrowLeft: 1, ArrowRight: 1,
                 KeyQ: 1, KeyE: 1, Space: 1, ShiftLeft: 1, ShiftRight: 1 };
  const typing = function (e) { const t = e.target && e.target.tagName; return t === 'INPUT' || t === 'SELECT' || t === 'TEXTAREA'; };
  window.addEventListener('keydown', function (e) {
    if (!engineOk() || e.ctrlKey || e.metaKey || e.altKey || typing(e)) return;
    st.keysSeen = true;
    if (e.code === 'Tab') {
      e.preventDefault();
      if (!e.repeat) toggle();
      return;
    }
    if (e.key === '?' || e.code === 'F1' || (e.code === 'KeyH' && st.mode !== 'auto')) {
      e.preventDefault();
      if (!e.repeat) { if (st.helpShown) hideHelp(); else showHelp(); }
      return;
    }
    if (e.code === 'KeyN' || (e.code === 'KeyB' && st.mode !== 'auto')) { e.preventDefault(); if (!e.repeat) followNext(e.code === 'KeyN' ? 1 : -1); return; }
    if (st.mode === 'auto') return;
    if (MOVE[e.code]) { keys.add(e.code); e.preventDefault(); if (anim) anim = null; return; }
    if (e.code === 'KeyF') { e.preventDefault(); if (!e.repeat) { toFree(); focus(); } return; }
    if (e.code === 'KeyC' && st.mode === 'follow') { e.preventDefault(); if (!e.repeat) ride(); return; }
    // Esc lets go of the unit (with the pointer captured the browser takes the first Esc to free it)
    if (e.code === 'Escape' && st.mode === 'follow' && !document.fullscreenElement) { e.preventDefault(); toFree(); }
  }, true);
  window.addEventListener('keyup', function (e) { keys.delete(e.code); }, true);
  window.addEventListener('blur', function () { keys.clear(); });
  document.addEventListener('visibilitychange', function () { keys.clear(); last = 0; });

  let drag = null;
  canvas.addEventListener('pointerdown', function (e) {
    if (!engineOk()) return;
    if (e.pointerType === 'touch') {
      if (!st.touch) { st.touch = true; canvas.classList.add('camtouch'); }
      touches.set(e.pointerId, { x: e.clientX, y: e.clientY, x0: e.clientX, y0: e.clientY, t0: performance.now(), moved: 0 });
      if (touches.size === 2) { let cx = 0, cy = 0; touches.forEach(function (t) { cx += t.x; cy += t.y; }); twoStart = [cx / 2, cy / 2]; pinch = { d0: twoDist(), d: 0, on: false }; }
      if (st.mode !== 'auto') { try { canvas.setPointerCapture(e.pointerId); } catch (x) { /* gone */ } e.preventDefault(); }
      return;
    }
    if (e.button !== 0 && e.button !== 2) return;
    // also with the automatic camera: a click on a unit follows it (nothing is dragged there)
    drag = { id: e.pointerId, moved: 0, t0: performance.now(), x: e.clientX, y: e.clientY };
    if (st.mode === 'auto') return;
    try { canvas.setPointerCapture(e.pointerId); } catch (x) { /* synthetic */ }
    canvas.classList.add('camdrag');
  });
  canvas.addEventListener('pointermove', function (e) {
    if (e.pointerType === 'touch') {
      const t = touches.get(e.pointerId);
      if (!t) return;
      const dx = e.clientX - t.x, dy = e.clientY - t.y;
      t.x = e.clientX; t.y = e.clientY; t.moved += Math.abs(dx) + Math.abs(dy);
      if (st.mode !== 'auto' && touches.size === 1) { look[0] += dx * cfg.touchSens; look[1] -= dy * cfg.touchSens; }
      else if (st.mode !== 'auto' && touches.size === 2) pinchMove();
      return;
    }
    if (st.mode === 'auto') { if (drag && drag.id === e.pointerId) drag.moved += Math.abs(e.movementX || 0) + Math.abs(e.movementY || 0); return; }
    const locked = document.pointerLockElement === canvas;
    if (!locked && !(drag && drag.id === e.pointerId)) return;
    const dx = e.movementX || 0, dy = e.movementY || 0;
    if (drag) drag.moved += Math.abs(dx) + Math.abs(dy);
    look[0] += dx * cfg.mouseSens;
    look[1] -= dy * cfg.mouseSens;
  });
  const pointerEnd = function (e) {
    if (e.pointerType === 'touch') {
      const t = touches.get(e.pointerId);
      touches.delete(e.pointerId);
      if (touches.size < 2) { twoStart = null; pinch = null; }
      if (!t || e.type !== 'pointerup') return;
      const now = performance.now();
      if (now - t.t0 < 280 && t.moved < 14 && touches.size === 0) {       // a tap
        // a tap on a unit follows it, unless a second tap comes (a double-tap takes / gives back the camera)
        clearTimeout(tapPick);
        const u = (lastTap && now - lastTap.t < 380) ? null : pickAt(e.clientX, e.clientY);
        if (u && !(fol && fol.id === u[0])) tapPick = setTimeout(function () { lastTap = null; follow(u); }, 300);
        if (lastTap && now - lastTap.t < 380 && Math.hypot(e.clientX - lastTap.x, e.clientY - lastTap.y) < 40) { lastTap = null; toggle(); }
        else lastTap = { t: now, x: e.clientX, y: e.clientY };
      }
      return;
    }
    if (!drag || drag.id !== e.pointerId) return;
    const click = e.type === 'pointerup' && drag.moved < 5 && performance.now() - drag.t0 < 350 && e.button === 0;
    drag = null;
    canvas.classList.remove('camdrag');
    if (!click) return;
    // a click on a unit follows it (with the pointer captured: the unit in the middle of the view)
    const lockedNow = document.pointerLockElement === canvas, r = canvas.getBoundingClientRect();
    const u = lockedNow ? pickAt(r.left + r.width / 2, r.top + r.height / 2) : pickAt(e.clientX, e.clientY);
    if (u) { if (!(fol && fol.id === u[0])) follow(u); return; }
    if (st.mode !== 'auto' && !lockedNow && canvas.requestPointerLock) {
      try { const r = canvas.requestPointerLock(); if (r && r.catch) r.catch(function () {}); } catch (x) { /* refused */ }
    }
  };
  canvas.addEventListener('pointerup', pointerEnd);
  canvas.addEventListener('pointercancel', pointerEnd);
  document.addEventListener('pointerlockchange', function () {
    st.locked = document.pointerLockElement === canvas;
    if (st.locked) hint('Mouse captured: Esc frees it', 2500);
  });
  canvas.addEventListener('wheel', function (e) {
    if (st.mode === 'auto') return;
    e.preventDefault();
    if (!e.deltaY) return;
    if (st.mode === 'follow') setFollowDist(st.followDist * Math.pow(1.15, e.deltaY < 0 ? -1 : 1));
    else setSpeed(st.speed * Math.pow(1.2, e.deltaY < 0 ? 1 : -1));
  }, { passive: false });
  window.addEventListener('gamepadconnected', function () { /* readPads picks it up */ });

  // ---- one step per animation frame --------------------------------------------------------------------------
  function frame(now) {
    requestAnimationFrame(frame);
    const dt = last ? Math.min(0.1, Math.max(0, (now - last) / 1000)) : 0;
    last = now;
    if (!engineOk()) { if (st.mode !== 'auto' && !opts.running()) { st.mode = 'auto'; st.follow = null; fol = null; showChip(); hideHelp(true); } return; }
    const m0 = M();
    const pad = readPads(dt);
    // how far the view reaches: eased, so the far haze does not jump when the camera is taken or given back
    if (m0._acweb_deepview) {
      const want = st.mode === 'auto' ? cfg.viewAuto : Math.max(cfg.viewAuto, (opts.viewDist && opts.viewDist()) || cfg.viewFree);
      if (view === 0) view = cfg.viewAuto;
      if (Math.abs(want - view) > 0.5) {
        view += (want - view) * (1 - Math.exp(-dt / 0.6));
        if (Math.abs(want - view) < 2) view = want;
        st.view = view;
        m0._acweb_deepview(view);
      }
    }
    if (st.mode === 'auto') return;
    st.frames++;
    const m = M(), prev = st.pos.slice();

    if (st.mode === 'follow' && fol) {
      const kk = function (a, b) { return (keys.has(a) || keys.has(b)) ? 1 : 0; };
      const tm = touchMove();
      const turn = kk('KeyD', 'ArrowRight') - kk('KeyA', 'ArrowLeft') + pad.move[0] + tm[0];
      const zoom = clamp(kk('KeyW', 'ArrowUp') - kk('KeyS', 'ArrowDown') + pad.move[1] + tm[1] + pad.up, -1, 1);
      const lift = kk('KeyE', 'Space') - (keys.has('KeyQ') || keys.has('ShiftLeft') || keys.has('ShiftRight') ? 1 : 0);
      const orbit = [look[0] + (pad.look[0] * Math.abs(pad.look[0]) * cfg.padYaw + turn * 1.5) * dt,
                     look[1] + pad.look[1] * Math.abs(pad.look[1]) * cfg.padPitch * dt];
      look = [0, 0];
      followFrame(m, dt, now, orbit, zoom, lift);
      return;
    }

    // look
    st.yaw += look[0] + pad.look[0] * Math.abs(pad.look[0]) * cfg.padYaw * dt;
    st.pitch = clamp(st.pitch + look[1] + pad.look[1] * Math.abs(pad.look[1]) * cfg.padPitch * dt, -cfg.pitchMax, cfg.pitchMax);
    look = [0, 0];
    if (st.yaw > Math.PI) st.yaw -= 2 * Math.PI; else if (st.yaw < -Math.PI) st.yaw += 2 * Math.PI;

    // move
    const k = function (a, b) { return (keys.has(a) || keys.has(b)) ? 1 : 0; };
    const tm = touchMove();
    let mx = k('KeyD', 'ArrowRight') - k('KeyA', 'ArrowLeft') + pad.move[0] + tm[0];
    let mz = k('KeyW', 'ArrowUp') - k('KeyS', 'ArrowDown') + pad.move[1] + tm[1];
    let my = (k('KeyE', 'Space') - (keys.has('KeyQ') || keys.has('ShiftLeft') || keys.has('ShiftRight') ? 1 : 0)) + pad.up;
    const n = Math.hypot(mx, mz);
    if (n > 1) { mx /= n; mz /= n; }
    my = clamp(my, -1, 1);
    if (anim && (mx || mz || my || dolly)) anim = null;

    if (anim) {
      anim.t = Math.min(1, anim.t + dt / anim.len);
      const s = anim.t * anim.t * (3 - 2 * anim.t);
      for (let i = 0; i < 3; i++) st.pos[i] = anim.from.pos[i] + (anim.to.pos[i] - anim.from.pos[i]) * s;
      st.pitch = anim.from.pitch + (anim.to.pitch - anim.from.pitch) * s;
      st.focusDist = anim.from.dist + (anim.to.dist - anim.from.dist) * s;
      if (anim.t >= 1) anim = null;
    } else {
      const d = dirOf(st.yaw, st.pitch), r = [Math.cos(st.yaw), 0, -Math.sin(st.yaw)];
      const want = [(r[0] * mx + d[0] * mz) * st.speed, (d[1] * mz + my) * st.speed, (r[2] * mx + d[2] * mz) * st.speed];
      const a = 1 - Math.exp(-dt / cfg.accelTau);
      for (let i = 0; i < 3; i++) { st.vel[i] += (want[i] - st.vel[i]) * a; st.pos[i] += st.vel[i] * dt + d[i] * dolly; }
      dolly = 0;
      // The look-at point (the sound's ear and the depth of field hang on it): what the view's centre hits.
      const hit = clamp(m._acweb_raydist(st.pos[0], st.pos[1], st.pos[2], d[0], d[1], d[2], 80), 26, 80);
      st.focusDist += (hit - st.focusDist) * (1 - Math.exp(-dt / 0.3));
    }
    confine.dt = dt;
    confine(prev);
    push();
  }

  return {
    state: st,
    config: cfg,
    toggle: toggle, enter: enter, leave: leave, focus: focus, setSpeed: setSpeed,
    follow: follow, followNext: followNext, toFree: toFree, pickAt: pickAt, units: unitList, ride: ride,
    orbit: function () { return fol ? { yaw: fol.yaw, pitch: fol.pitch, dist: st.followDist * fol.scale, tgt: fol.tgt, blending: !!fol.blend, ride: !!fol.ride } : null; },
    showHelp: showHelp, hideHelp: hideHelp,
    // The level runs: start the frame loop and say how to take the camera.
    start: function () {
      if (ready) return;
      ready = true;
      st.touch = !!(window.matchMedia && window.matchMedia('(pointer: coarse)').matches);
      if (st.touch) canvas.classList.add('camtouch');
      requestAnimationFrame(frame);
      setTimeout(function () {
        if (st.mode === 'auto' && opts.running()) hint((st.touch ? 'Double-tap: fly the camera yourself \u00b7 tap a unit: follow it' : 'Tab: fly the camera yourself \u00b7 click a unit: follow it \u00b7 ?: controls'), 7000);
      }, 2500);
    },
  };
};
