// autocolobot duel page: the free-fly camera (Tab takes the camera from the director, Tab gives it back).
//
// Watch-only: the engine drops every input event on this page (COLOBOT_INPUT=0, app.cpp), and this script only
// moves the view through the capture hook acweb_camera (a pinned script camera, drawn-only). The simulation never
// sees it: a seed plays the same duel whatever the camera does.
//
//   keyboard  Tab toggle · W A S D / arrows move along the view · Q / Shift down, E / Space up · F next fight · ? help
//   mouse     drag to look · click to capture the pointer (Esc frees it) · wheel = fly speed
//   gamepad   left stick move · right stick look · LT down, RT up · A toggle · Y fight · LB / RB speed
//   touch     one finger look · two fingers move · double-tap toggle
//
// Engine exports used (level/robotmain.cpp; metres): _acweb_camera_get (-> Module.acwebCam), _acweb_camera,
// _acweb_camera_handback, _acweb_ground, _acweb_raydist, _acweb_bounds, _acweb_fights (-> Module.acwebFights).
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
    ceiling: 220,         // m
    edge: 6,              // m kept from the terrain's edge
    pitchMax: 1.45,       // rad (83 degrees)
    helpMs: 9000,
  }, opts.config || {});

  const st = {
    mode: 'auto',                    // 'auto' (the director) or 'free'
    pos: [0, 0, 0], vel: [0, 0, 0], yaw: 0, pitch: 0, focusDist: 30,
    speed: cfg.speed, locked: false, pad: null, padMapping: null, touch: false,
    toggles: 0, focuses: 0, frames: 0, helpShown: false,
  };
  const keys = new Set();
  let look = [0, 0];                 // pending mouse / touch look, radians
  let bounds = 0, last = 0, anim = null, lastFocus = { t: -1e9, i: 0 };
  let ready = false;

  // ---- overlay: a chip (which camera) and the controls panel -------------------------------------------------
  const css = document.createElement('style');
  css.textContent =
    '#camChip{position:absolute;left:10px;top:10px;z-index:5;display:none;padding:4px 11px;border-radius:13px;' +
    'background:rgba(0,0,0,.55);color:#eee;font:13px sans-serif;pointer-events:none;border:1px solid rgba(255,255,255,.25)}' +
    '#camChip.shown{display:block}#camChip b{color:#fd6}' +
    '#camHelp{position:absolute;right:12px;bottom:12px;z-index:5;display:none;padding:10px 16px 11px;border-radius:8px;' +
    'background:rgba(0,0,0,.68);color:#eee;font:13px/1.55 sans-serif;pointer-events:none;transition:opacity .7s;' +
    'max-width:min(430px,calc(100% - 24px));box-sizing:border-box}' +
    '#camHelp.shown{display:block}#camHelp.fade{opacity:0}' +
    '#camHelp h4{margin:0 0 4px;font:bold 14px sans-serif;color:#fd6}' +
    '#camHelp table{border-collapse:collapse}#camHelp td{padding:0 0 0 0;vertical-align:top}' +
    '#camHelp td:first-child{color:#9cf;white-space:nowrap;padding-right:12px}' +
    '#camHelp .sec td{padding-top:5px}#camHelp small{display:block;margin-top:5px;color:#aaa;font-size:12px}' +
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
    const free = st.mode === 'free';
    const rows = [];
    const row = function (k, v, sec) { rows.push('<tr' + (sec ? ' class="sec"' : '') + '><td>' + k + '</td><td>' + v + '</td></tr>'); };
    row('Tab', free ? 'back to the automatic camera' : 'fly the camera yourself');
    row('W A S D / arrows', 'fly (along the view)');
    row('Q / Shift &middot; E / Space', 'down &middot; up');
    row('Mouse', 'drag to look &middot; click = capture (Esc frees) &middot; wheel = speed');
    row('F', 'jump to the nearest fight (again: the next one)');
    if (st.pad) {
      row('Gamepad', 'left stick fly &middot; right stick look', true);
      row('LT / RT', 'down &middot; up');
      row('A &middot; Y &middot; LB / RB', 'take or give back the camera &middot; fight &middot; speed');
    } else {
      row('Gamepad', 'press a button on it to use it (A = take the camera)', true);
    }
    if (st.touch) row('Touch', 'one finger look &middot; two fingers fly &middot; double-tap = take / give back', true);
    return '<h4>' + (free ? 'Free camera' : 'Camera: automatic') + '</h4><table>' + rows.join('') +
      '</table><small>? shows this again &middot; the duel plays the same whatever you do</small>';
  }
  function showHelp(ms) {
    clearTimeout(helpTimer);
    help.innerHTML = helpHtml();
    help.classList.remove('fade');
    help.classList.add('shown');
    st.helpShown = true;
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
  function showChip() {
    const free = st.mode === 'free';
    chip.innerHTML = free ? '<b>Free camera</b> &middot; ' + (st.touch && !keys.size ? 'double-tap' : (st.pad ? 'Tab / A' : 'Tab')) + ': automatic &middot; ?: controls' : '';
    chip.classList.toggle('shown', free);
    canvas.classList.toggle('camfree', free);
    if (opts.onMode) opts.onMode(st.mode);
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
    const lim = Math.max(10, bounds - cfg.edge);
    for (const i of [0, 2]) {
      const max = Math.max(lim, Math.abs(prev[i]));
      if (Math.abs(p[i]) > max) { p[i] = Math.sign(p[i]) * max; st.vel[i] = 0; }
    }
    const top = Math.max(cfg.ceiling, prev[1]);
    if (p[1] > top) { p[1] = top; st.vel[1] = Math.min(0, st.vel[1]); }
    let g = m._acweb_ground(p[0], p[2]);
    for (const o of [[1.5, 0], [-1.5, 0], [0, 1.5], [0, -1.5]]) g = Math.max(g, m._acweb_ground(p[0] + o[0], p[2] + o[1]));
    if (p[1] < g + cfg.minHeight) { p[1] = g + cfg.minHeight; st.vel[1] = Math.max(0, st.vel[1]); }
  }
  function push() {
    const d = dirOf(st.yaw, st.pitch), p = st.pos, f = st.focusDist;
    M()._acweb_camera(1, p[0], p[1], p[2], p[0] + d[0] * f, p[1] + d[1] * f, p[2] + d[2] * f);
  }
  function enter() {
    if (st.mode === 'free' || !engineOk()) return false;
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
    st.mode = 'free';
    st.toggles++;
    st.start = { eye: c.slice(0, 3), look: c.slice(3, 6) };
    m._acweb_camera(1, c[0], c[1], c[2], c[3], c[4], c[5]);   // this frame: exactly the director's view
    if (document.activeElement && document.activeElement !== canvas && document.activeElement.blur) document.activeElement.blur();
    showChip();
    showHelp();
    return true;
  }
  function leave() {
    if (st.mode !== 'free') return false;
    st.mode = 'auto';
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
  function toggle() { return st.mode === 'free' ? leave() : enter(); }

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
    if (!quiet) hint('Fly speed: ' + (st.speed < 10 ? st.speed.toFixed(1) : Math.round(st.speed)) + ' m/s', 1200);
  }

  // ---- gamepad ----------------------------------------------------------------------------------------------
  const padPrev = {};      // per pad index: buttons down last frame
  const trigSeen = {};     // non-standard pads: a trigger axis counts once it has moved (it rests at -1, reads 0 before)
  function dead(x, y) {
    const r = Math.hypot(x, y);
    if (r < cfg.deadZone) return [0, 0];
    const k = Math.min(1, (r - cfg.deadZone) / (1 - cfg.deadZone)) / r;
    return [x * k, y * k];
  }
  function readPads() {
    const out = { move: [0, 0], look: [0, 0], up: 0, any: false };
    let pads = [];
    try { pads = navigator.getGamepads ? navigator.getGamepads() : []; } catch (e) { pads = []; }
    let seen = null;
    for (const p of pads) {
      if (!p || !p.connected || !p.buttons || !p.axes) continue;
      seen = seen || p;
      const std = p.mapping === 'standard' || p.axes.length < 6;
      const a = p.axes, b = function (i) { return p.buttons[i] ? (p.buttons[i].value || (p.buttons[i].pressed ? 1 : 0)) : 0; };
      const ls = dead(a[0] || 0, a[1] || 0);
      const rs = std ? dead(a[2] || 0, a[3] || 0) : dead(a[3] || 0, a[4] || 0);
      let lt, rt;
      if (std) { lt = b(6); rt = b(7); }
      else {
        const ts = trigSeen[p.index] = trigSeen[p.index] || [false, false];
        if (a[2] !== 0) ts[0] = true;
        if (a[5] !== 0) ts[1] = true;
        lt = ts[0] ? (a[2] + 1) / 2 : 0;
        rt = ts[1] ? (a[5] + 1) / 2 : 0;
      }
      lt = lt > 0.08 ? lt : 0; rt = rt > 0.08 ? rt : 0;
      out.move[0] += ls[0]; out.move[1] += -ls[1];
      out.look[0] += rs[0]; out.look[1] += -rs[1];
      out.up += rt - lt;
      // edges: A (0) toggle, Y (3; X on a non-standard pad's layout varies) fight, LB/RB (4/5) speed, Start (9) help
      const prev = padPrev[p.index] || [];
      const down = p.buttons.map(function (x) { return !!(x && x.pressed); });
      const hit = function (i) { return down[i] && !prev[i]; };
      padPrev[p.index] = down;
      if (down.some(Boolean) || ls[0] || ls[1] || rs[0] || rs[1]) out.any = true;
      if (hit(0)) toggle();
      if (st.mode === 'free') {
        if (hit(3)) focus();
        if (hit(4)) setSpeed(st.speed / 1.5);
        if (hit(5)) setSpeed(st.speed * 1.5);
        if (hit(9)) { if (st.helpShown) hideHelp(); else showHelp(); }
      }
    }
    const id = seen ? (seen.id || 'gamepad') : null;
    if (id !== st.pad) {
      const first = !st.pad && id;
      st.pad = id;
      st.padMapping = seen ? (seen.mapping || 'none') : null;
      if (first && ready) hint('Gamepad ready: A ' + (st.mode === 'free' ? 'gives the camera back' : 'takes the camera'), 4000);
      if (st.helpShown) help.innerHTML = helpHtml();
      showChip();
    }
    return out;
  }

  // ---- touch: one finger looks, two fingers fly (a drag from where they landed = a stick) ----------------------
  const touches = new Map();
  let twoStart = null, lastTap = null;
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
    if (e.code === 'Tab') {
      e.preventDefault();
      if (!e.repeat) toggle();
      return;
    }
    if (e.key === '?' || e.code === 'F1' || (e.code === 'KeyH' && st.mode === 'free')) {
      e.preventDefault();
      if (!e.repeat) { if (st.helpShown) hideHelp(); else showHelp(); }
      return;
    }
    if (st.mode !== 'free') return;
    if (MOVE[e.code]) { keys.add(e.code); e.preventDefault(); if (anim) anim = null; return; }
    if (e.code === 'KeyF') { e.preventDefault(); if (!e.repeat) focus(); }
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
      if (touches.size === 2) { let cx = 0, cy = 0; touches.forEach(function (t) { cx += t.x; cy += t.y; }); twoStart = [cx / 2, cy / 2]; }
      if (st.mode === 'free') { try { canvas.setPointerCapture(e.pointerId); } catch (x) { /* gone */ } e.preventDefault(); }
      return;
    }
    if (st.mode !== 'free' || (e.button !== 0 && e.button !== 2)) return;
    drag = { id: e.pointerId, moved: 0, t0: performance.now() };
    try { canvas.setPointerCapture(e.pointerId); } catch (x) { /* synthetic */ }
    canvas.classList.add('camdrag');
  });
  canvas.addEventListener('pointermove', function (e) {
    if (e.pointerType === 'touch') {
      const t = touches.get(e.pointerId);
      if (!t) return;
      const dx = e.clientX - t.x, dy = e.clientY - t.y;
      t.x = e.clientX; t.y = e.clientY; t.moved += Math.abs(dx) + Math.abs(dy);
      if (st.mode === 'free' && touches.size === 1) { look[0] += dx * cfg.touchSens; look[1] -= dy * cfg.touchSens; }
      return;
    }
    if (st.mode !== 'free') return;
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
      if (touches.size < 2) twoStart = null;
      if (!t || e.type !== 'pointerup') return;
      const now = performance.now();
      if (now - t.t0 < 280 && t.moved < 14 && touches.size === 0) {       // a tap
        if (lastTap && now - lastTap.t < 380 && Math.hypot(e.clientX - lastTap.x, e.clientY - lastTap.y) < 40) { lastTap = null; toggle(); }
        else lastTap = { t: now, x: e.clientX, y: e.clientY };
      }
      return;
    }
    if (!drag || drag.id !== e.pointerId) return;
    const click = e.type === 'pointerup' && drag.moved < 5 && performance.now() - drag.t0 < 350 && e.button === 0;
    drag = null;
    canvas.classList.remove('camdrag');
    if (click && st.mode === 'free' && document.pointerLockElement !== canvas && canvas.requestPointerLock) {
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
    if (st.mode !== 'free') return;
    e.preventDefault();
    if (e.deltaY) setSpeed(st.speed * Math.pow(1.2, e.deltaY < 0 ? 1 : -1));
  }, { passive: false });
  window.addEventListener('gamepadconnected', function () { /* readPads picks it up */ });

  // ---- one step per animation frame --------------------------------------------------------------------------
  function frame(now) {
    requestAnimationFrame(frame);
    const dt = last ? Math.min(0.1, Math.max(0, (now - last) / 1000)) : 0;
    last = now;
    if (!engineOk()) { if (st.mode === 'free' && !opts.running()) { st.mode = 'auto'; showChip(); hideHelp(true); } return; }
    const pad = readPads();
    if (st.mode !== 'free') return;
    st.frames++;
    const m = M(), prev = st.pos.slice();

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
    if (anim && (mx || mz || my)) anim = null;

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
      for (let i = 0; i < 3; i++) { st.vel[i] += (want[i] - st.vel[i]) * a; st.pos[i] += st.vel[i] * dt; }
      // The look-at point (the sound's ear and the depth of field hang on it): what the view's centre hits.
      const hit = clamp(m._acweb_raydist(st.pos[0], st.pos[1], st.pos[2], d[0], d[1], d[2], 80), 26, 80);
      st.focusDist += (hit - st.focusDist) * (1 - Math.exp(-dt / 0.3));
    }
    confine(prev);
    push();
  }

  return {
    state: st,
    config: cfg,
    toggle: toggle, enter: enter, leave: leave, focus: focus, setSpeed: setSpeed,
    showHelp: showHelp, hideHelp: hideHelp,
    // The level runs: start the frame loop and say how to take the camera.
    start: function () {
      if (ready) return;
      ready = true;
      st.touch = !!(window.matchMedia && window.matchMedia('(pointer: coarse)').matches);
      if (st.touch) canvas.classList.add('camtouch');
      requestAnimationFrame(frame);
      setTimeout(function () {
        if (st.mode === 'auto' && opts.running()) hint((st.touch ? 'Double-tap' : 'Tab') + ': fly the camera yourself \u00b7 ?: controls', 7000);
      }, 2500);
    },
  };
};
