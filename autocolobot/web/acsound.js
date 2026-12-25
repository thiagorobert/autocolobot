/*
 * autocolobot in the browser: the sound mixer (Web Audio). The engine's web sound backend
 * (colobot/src/sound/websound) calls Module.acSound.*; everything audible is decided here.
 *
 *   engine voice -> [gain: amplitude curve x distance] -> [pan] -> category bus -> sfx bus --+
 *   music (lazy-loaded, starts with the first unmute) -> music bus (ducked by explosions) ---+-> master -> limiter -> soft clip -> out
 *
 * - Browsers start audio only after a user gesture: the context is created (or resumed) by the page's
 *   sound button / the first click; until then the mixer only keeps track of the looped voices
 *   (engines, buildings), so they start in the right state when the sound comes on.
 * - The sound pack (one file, Ogg Vorbis, an index in the build manifest) is fetched once the level
 *   is running, and the music only when the sound is switched on.
 * - 3D: a voice's level follows its distance to the "ear", a point near what the camera looks at
 *   (an autonomous camera flies high: measured from the eye, everything would be far away).
 *   On-screen action is loud, off-screen action is quiet but there.
 * - A voice cap with stealing (lowest category priority, then the quietest), a per-sound limit
 *   and a minimum interval, so 4x game speed and bursts don't pile up into noise.
 * - The engine never waits for, or reads anything back from, the mixer: sound can't change the game.
 *
 * Page parameters: sound=0|1 (1: try to start without a click; browsers allow it only for sites the
 * user plays media on), vol=<0..1>, music=0|1|<0..1>, sfx=<0..1>, voices=<n>, sndlog=1.
 */
(function () {
  'use strict';

  // Bus gains set from the duel's event log (sound/offline_mix.py, one category at a time): shots and their hits
  // at the same loudness, alerts and machinery ~10 dB under them, engines a bed.
  // Categories: bus gain (dB), priority (higher wins a voice), max simultaneous voices,
  // minimum interval between two starts of the same sound (s), distance model scale.
  const CATS = {
    weapon:    { db:   3, prio: 6, max: 6, gap: 0.045, near: 1.0 },
    explosion: { db:   0, prio: 8, max: 5, gap: 0.060, near: 1.6 },
    impact:    { db:  -9, prio: 5, max: 5, gap: 0.050, near: 1.0 },
    shield:    { db:  -6, prio: 5, max: 2, gap: 0.100, near: 1.0 },
    engine:    { db: -12, prio: 2, max: 8, gap: 0.000, near: 0.8 },
    building:  { db: -11, prio: 3, max: 5, gap: 0.080, near: 1.0 },
    creature:  { db:  -8, prio: 4, max: 4, gap: 0.080, near: 1.0 },
    human:     { db:  -8, prio: 3, max: 3, gap: 0.050, near: 0.8 },
    ambient:   { db: -10, prio: 1, max: 3, gap: 0.100, near: 1.0 },
    ui:        { db: -17, prio: 7, max: 3, gap: 0.100, near: 1.0 },
  };
  // SoundType (sound/sound_type.h) -> category
  const CAT_OF = {};
  (function () {
    const set = function (cat, ids) { ids.forEach(function (i) { CAT_OF[i] = cat; }); };
    set('weapon', [25, 49, 78]);
    set('explosion', [2, 33, 56, 57, 58, 76]);
    set('impact', [1, 50, 53, 54, 55, 65, 75, 79, 80]);
    set('shield', [48, 51]);
    set('engine', [3, 4, 6, 7, 8, 32, 46, 47, 71, 81]);
    set('building', [10, 11, 15, 16, 17, 18, 19, 30, 38, 40, 42, 43, 44, 74, 24]);
    set('creature', [20, 34, 35, 36, 37, 45, 66]);
    set('human', [5, 12, 13, 26, 27, 28, 59, 60, 63, 69, 70]);
    set('ambient', [21, 23, 39, 67, 77]);
    set('ui', [0, 9, 14, 22, 29, 31, 41, 52, 61, 62, 64, 68, 72, 73, 82]);
  })();
  // A unit shot down burns (the engine starts the fire loop, SOUND_BURN) instead of exploding, so a kill would
  // pass almost unheard: the mixer adds a blast of its own where the fire starts. Presentation only.
  const KILL_ON = 21, KILL_BLAST = 56;
  const DUCKERS = { 2: 1.0, 56: 0.8, 57: 1.0, 58: 0.8, 33: 0.5, 76: 0.8 };   // explosions that duck the music

  const dbToGain = function (db) { return Math.pow(10, db / 20); };
  const clamp = function (x, a, b) { return x < a ? a : x > b ? b : x; };

  function create(opts) {
    const params = opts.params || new URLSearchParams('');
    const num = function (name, def) {
      const v = parseFloat(params.get(name));
      return isFinite(v) ? v : def;
    };
    const cfg = {
      master: clamp(num('vol', 1.0), 0, 1.5),
      sfx: clamp(num('sfx', 1.0), 0, 2) * 1.8,   // +5 dB: the pack's targets leave the limiter headroom
      music: params.get('music') === '0' ? 0 : clamp(num('music', 1.0) || 1.0, 0, 2),
      musicDb: -7,             // music bus under the effects (the track is at -18 dB)
      voices: Math.round(clamp(num('voices', 24), 4, 64)),
      ampExp: 0.35,            // gain = amplitude ^ ampExp (the OpenAL backend: 0.2)
      earDist: 28,             // the ear sits at most this far from the look-at point, towards the eye
      refDist: 22,             // full level within this distance of the ear
      maxDist: 320,            // silent beyond
      rolloff: 1.15,
      panWidth: 0.9,
      bedDb: -6,               // the wind bed (the asset is at -24 dB already)
      duckDb: -9, duckAttack: 0.03, duckHold: 0.35, duckRelease: 0.9,
      log: params.get('sndlog') === '1',
    };
    const manifest = opts.manifest || null;   // { pack, sounds: {id: [offset, length]}, music: {name: file}, base }
    const stats = { state: manifest ? 'off' : 'none', enabled: false, ctx: 'none', loaded: 0, packBytes: 0, musicBytes: 0,
                    played: 0, dropped: 0, stolen: 0, limited: 0, voices: 0, loops: 0, peakVoices: 0, ducks: 0, kills: 0,
                    music: 'off', byCat: {}, bySound: {} };
    const log = function () { if (cfg.log) console.log.apply(console, ['ACSND'].concat([].slice.call(arguments))); };

    let ctx = null, master = null, limiter = null, ceiling = null, sfxBus = null, musicBus = null, duckGain = null, gameGain = null;
    const buses = {};
    const buffers = {};        // SoundType -> AudioBuffer
    let packData = null, packState = 'none', decodeQueued = false;
    const voices = new Map();  // engine id -> voice
    const ended = [];          // ids to report to the engine at the next frame
    const lastStart = {};      // SoundType -> context time of its last start
    const ear = { x: 0, y: 0, z: 0, rx: 1, rz: 0, set: false };
    let muted = false, wantOn = false, musicEl = null, musicState = 'off', onChange = opts.onChange || function () {};
    let capture = null, bed = null, ownId = 0;
    const BED = 102, WIN = 100, LOSE = 101;   // the pack's extras (sound/synth.py)

    // ---- assets ----------------------------------------------------------------------------------
    // The page's fetch that goes on across a broken connection (index.html: netFetch; a few tries, then the error).
    // A pack or a music that does not come leaves the game silent, never stopped: nothing waits for either.
    const netFetch = function (url, o) { return window.acweb && acweb.fetch ? acweb.fetch(url, o) : fetch(url); };
    function fetchPack() {
      if (!manifest || !manifest.pack || packState !== 'none') return;
      packState = 'loading';
      netFetch((manifest.base || '') + manifest.pack, { size: (manifest.bytes && manifest.bytes.pack) || 0 }).then(function (r) {
        if (!r.ok) throw new Error('HTTP ' + r.status);
        return r.arrayBuffer();
      }).then(function (buf) {
        packData = buf; packState = 'loaded'; stats.packBytes = buf.byteLength;
        log('pack', buf.byteLength);
        decodeAll();
      }).catch(function (e) { packState = 'error'; stats.state = 'error'; console.warn('ACSND: sound pack: ' + e); });
    }
    function decodeAll() {
      if (!ctx || !packData || decodeQueued) return;
      decodeQueued = true;
      const ids = Object.keys(manifest.sounds);
      let i = 0;
      const next = function () {   // a few at a time: decoding runs off the main thread, but don't flood it
        for (let k = 0; k < 6 && i < ids.length; k++, i++) {
          const id = ids[i], e = manifest.sounds[id];
          ctx.decodeAudioData(packData.slice(e[0], e[0] + e[1])).then(function (b) {
            buffers[id] = b; stats.loaded++;
            if (stats.loaded === ids.length) { packData = null; log('decoded', ids.length); startLoops(); }
          }, function (err) { console.warn('ACSND: sound ' + id + ': ' + err); });
        }
        if (i < ids.length) setTimeout(next, 0);
      };
      next();
    }

    // ---- graph -----------------------------------------------------------------------------------
    function buildGraph() {
      const AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) { stats.state = 'unsupported'; return false; }
      ctx = new AC({ latencyHint: 'interactive' });
      limiter = ctx.createDynamicsCompressor();
      limiter.threshold.value = -9; limiter.knee.value = 6; limiter.ratio.value = 12;
      limiter.attack.value = 0.003; limiter.release.value = 0.18;
      master = ctx.createGain(); master.gain.value = cfg.master;
      // The compressor's attack lets the first milliseconds of a blast through (measured: +1.3 dBFS, clipped
      // samples), so a soft clipper closes the chain: linear to 0.7, never above 0.98.
      const pre = ctx.createGain(); pre.gain.value = 0.5;      // the curve's input range [-1, 1] stands for [-2, 2]
      ceiling = ctx.createWaveShaper();
      const curve = new Float32Array(4097);
      for (let i = 0; i < curve.length; i++) {
        const u = (i / 2048 - 1) * 2, a = Math.abs(u);
        curve[i] = a < 0.7 ? u : Math.sign(u) * (0.7 + 0.28 * Math.tanh((a - 0.7) / 0.28));
      }
      ceiling.curve = curve; ceiling.oversample = '2x';
      master.connect(limiter); limiter.connect(pre); pre.connect(ceiling); ceiling.connect(ctx.destination);
      gameGain = ctx.createGain(); gameGain.gain.value = muted ? 0 : 1;   // the engine's MuteAll (pause)
      sfxBus = ctx.createGain(); sfxBus.gain.value = cfg.sfx;
      sfxBus.connect(gameGain); gameGain.connect(master);
      for (const name in CATS) {
        const g = ctx.createGain(); g.gain.value = dbToGain(CATS[name].db);
        g.connect(sfxBus); buses[name] = g;
      }
      duckGain = ctx.createGain(); duckGain.gain.value = 1;
      musicBus = ctx.createGain(); musicBus.gain.value = cfg.music * dbToGain(cfg.musicDb);
      musicBus.connect(duckGain); duckGain.connect(master);
      ctx.onstatechange = function () { stats.ctx = ctx.state; refresh(); };
      stats.ctx = ctx.state;
      return true;
    }
    function running() { return ctx && ctx.state === 'running' && wantOn; }
    function refresh() {
      stats.enabled = !!running();
      stats.state = !manifest ? 'none' : stats.enabled ? 'on' : (wantOn ? 'waiting' : 'off');
      if (stats.enabled) { decodeAll(); startLoops(); startMusic(); }
      onChange(stats);
    }

    // ---- 3D --------------------------------------------------------------------------------------
    // -> [gain 0..1, pan -1..1] of a voice at its position
    function spatial(v) {
      if (v.rel || !ear.set) return [1, 0];
      const dx = v.x - ear.x, dy = v.y - ear.y, dz = v.z - ear.z;
      const d = Math.sqrt(dx * dx + dy * dy + dz * dz);
      const near = cfg.refDist * v.cat.near, far = cfg.maxDist * v.cat.near;
      let g = 1;
      if (d > near) {
        g = near / (near + cfg.rolloff * (d - near));
        g *= clamp((far - d) / (far * 0.25), 0, 1);       // fade to silence over the last quarter
      }
      const dh = Math.sqrt(dx * dx + dz * dz);
      const pan = dh > 1 ? clamp((dx * ear.rx + dz * ear.rz) / Math.max(dh, cfg.refDist), -1, 1) * cfg.panWidth : 0;
      return [g, pan];
    }
    function level(v) { return Math.pow(Math.max(v.amp, 0), cfg.ampExp); }

    // ---- voices ----------------------------------------------------------------------------------
    function attach(v, offset) {   // give a voice its nodes
      const buf = buffers[v.snd];
      if (!buf) return false;
      const src = ctx.createBufferSource();
      src.buffer = buf; src.loop = v.loop;
      src.playbackRate.value = clamp(v.freq, 0.05, 8);
      const g = ctx.createGain(), sp = spatial(v);
      v.sg = sp[0];
      g.gain.value = level(v) * sp[0];
      let out = g;
      if (ctx.createStereoPanner) {
        const p = ctx.createStereoPanner(); p.pan.value = sp[1];
        g.connect(p); out = p; v.pan = p;
      }
      src.connect(g); out.connect(buses[v.catName]);
      v.src = src; v.gain = g; v.out = out;
      src.onended = function () { if (v.src === src) { detach(v); finish(v, true); } };
      src.start(0, v.loop && offset ? offset % buf.duration : 0);
      stats.voices++; if (stats.voices > stats.peakVoices) stats.peakVoices = stats.voices;
      return true;
    }
    function detach(v, fade) {
      const src = v.src, g = v.gain, out = v.out;
      if (!src) return;
      v.src = v.gain = v.out = v.pan = null;
      src.onended = null;
      stats.voices--;
      if (fade && ctx.state === 'running') {
        const t = ctx.currentTime;
        g.gain.cancelScheduledValues(t); g.gain.setTargetAtTime(0, t, 0.012);
        try { src.stop(t + 0.08); } catch (e) { /* not started */ }
        setTimeout(function () { out.disconnect(); }, 150);
      } else {
        try { src.stop(); } catch (e) { /* not started */ }
        out.disconnect();
      }
    }
    function finish(v, tellEngine) {
      if (voices.get(v.id) === v) voices.delete(v.id);
      if (v.loop) stats.loops--;
      if (tellEngine) ended.push(v.id);
    }
    function audible(v) { return level(v) * (v.src ? v.sg : spatial(v)[0]) * dbToGain(v.cat.db); }
    // Make room for a voice of category `cat` with loudness `loud`: false if it should not play.
    function makeRoom(cat, catName, loud) {
      let inCat = 0, total = 0, weakestCat = null, weakest = null;
      voices.forEach(function (o) {
        if (!o.src) return;
        total++;
        const a = audible(o);
        if (o.catName === catName) { inCat++; if (!weakestCat || a < weakestCat.a) weakestCat = { v: o, a: a }; }
        const score = o.cat.prio * 10 + a;
        if (!weakest || score < weakest.s) weakest = { v: o, a: a, s: score };
      });
      if (inCat >= cat.max) {
        if (weakestCat.a > loud) return false;
        steal(weakestCat.v);
        total--;
      }
      if (total >= cfg.voices) {
        if (weakest.s > cat.prio * 10 + loud) return false;
        steal(weakest.v);
      }
      return true;
    }
    function steal(o) {
      stats.stolen++;
      detach(o, true);
      if (!o.loop) finish(o, true);   // a looped voice stays (virtual) and may come back
    }
    function startBed() {            // the wind: a quiet bed under everything, so silence is never digital
      if (bed || !buffers[BED] || cfg.bedDb <= -60) return;
      const src = ctx.createBufferSource(), g = ctx.createGain();
      src.buffer = buffers[BED]; src.loop = true; g.gain.value = 0;
      src.connect(g); g.connect(sfxBus); src.start();
      g.gain.setTargetAtTime(dbToGain(cfg.bedDb), ctx.currentTime, 1.0);
      bed = { src: src, gain: g };
    }
    function startLoops() {          // looped voices without nodes: start those worth hearing
      if (!running()) return;
      startBed();
      voices.forEach(function (v) {
        if (v.loop && !v.src && buffers[v.snd] && audible(v) > 0.004 && makeRoom(v.cat, v.catName, audible(v))) {
          attach(v, ctx.currentTime - v.t0);
        }
      });
    }

    // ---- music -----------------------------------------------------------------------------------
    function startMusic() {
      if (!running() || !manifest || !manifest.music || cfg.music <= 0 || musicState !== 'off') return;
      const file = manifest.music.duel || manifest.music[Object.keys(manifest.music)[0]];
      if (!file) return;
      musicState = 'loading'; stats.music = 'loading';
      netFetch((manifest.base || '') + file).then(function (r) {
        if (!r.ok) throw new Error('HTTP ' + r.status);
        return r.arrayBuffer();
      }).then(function (buf) { stats.musicBytes = buf.byteLength; return ctx.decodeAudioData(buf); }).then(function (b) {
        const src = ctx.createBufferSource();
        src.buffer = b; src.loop = true;
        const g = ctx.createGain(); g.gain.value = 0;
        src.connect(g); g.connect(musicBus);
        src.start();
        g.gain.setTargetAtTime(1, ctx.currentTime, 0.8);
        musicEl = { src: src, gain: g };
        musicState = 'playing'; stats.music = 'playing'; onChange(stats);
      }).catch(function (e) { musicState = 'error'; stats.music = 'error'; console.warn('ACSND: music: ' + e); });
    }
    function duck(amount) {
      if (!ctx || !duckGain) return;
      const t = ctx.currentTime, g = dbToGain(cfg.duckDb * clamp(amount, 0, 1));
      stats.ducks++;
      duckGain.gain.cancelScheduledValues(t);
      duckGain.gain.setTargetAtTime(g, t, cfg.duckAttack);
      duckGain.gain.setTargetAtTime(1, t + cfg.duckHold, cfg.duckRelease / 3);
    }

    // ---- the engine's calls (Module.acSound) -----------------------------------------------------
    const api = {
      stats: stats, cfg: cfg, cats: CATS, WIN: WIN, LOSE: LOSE,
      play: function (id, snd, x, y, z, rel, amp, freq, loop) {
        const catName = CAT_OF[snd] || 'ambient', cat = CATS[catName];
        const v = { id: id, snd: snd, x: x, y: y, z: z, rel: !!rel, amp: amp, freq: freq, loop: !!loop,
                    catName: catName, cat: cat, src: null, gain: null, out: null, pan: null, sg: 1, t0: 0 };
        if (!v.loop) {
          // one-shots play now or never
          // (amplitude ~0: the physics' resting contacts ask for a thump at every step)
          if (!running() || !buffers[snd] || amp < 0.004) { stats.dropped++; ended.push(id); return; }
          const now = ctx.currentTime, loud = audible(v);
          if (loud < 0.003) { stats.dropped++; ended.push(id); return; }
          if (now - (lastStart[snd] || -1) < cat.gap || !makeRoom(cat, catName, loud)) { stats.limited++; ended.push(id); return; }
          lastStart[snd] = now;
          voices.set(id, v);
          attach(v, 0);
          if (DUCKERS[snd] && loud > 0.12) duck(DUCKERS[snd] * clamp(loud * 3, 0.3, 1));
        } else {
          voices.set(id, v); stats.loops++;
          v.t0 = ctx ? ctx.currentTime : 0;
          if (snd === KILL_ON && !rel && id > 0) { stats.kills++; api.play(-(++ownId), KILL_BLAST, x, y, z, 0, 1.0, 0.94 + 0.03 * (ownId % 5), 0); }
          if (running() && buffers[snd] && audible(v) > 0.004 && makeRoom(cat, catName, audible(v))) attach(v, 0);
        }
        stats.played++;
        stats.byCat[catName] = (stats.byCat[catName] || 0) + 1;
        stats.bySound[snd] = (stats.bySound[snd] || 0) + 1;
      },
      set: function (id, amp, freq) {
        const v = voices.get(id);
        if (!v) return;
        v.amp = amp; v.freq = freq;
        if (v.src) {
          const t = ctx.currentTime;
          v.gain.gain.setTargetAtTime(level(v) * v.sg, t, 0.02);
          v.src.playbackRate.setTargetAtTime(clamp(freq, 0.05, 8), t, 0.02);
        }
      },
      pos: function (id, x, y, z) {
        const v = voices.get(id);
        if (v) { v.x = x; v.y = y; v.z = z; }
      },
      restart: function (id) {
        const v = voices.get(id);
        if (!v || !v.src) return;
        detach(v, true);
        attach(v, 0);
      },
      stop: function (id) {
        const v = voices.get(id);
        if (!v) return;
        detach(v, true);
        finish(v, false);
      },
      stopAll: function () {
        voices.forEach(function (v) { detach(v, true); });
        voices.clear(); stats.loops = 0;
      },
      mute: function (m) {
        muted = !!m;
        if (gameGain) gameGain.gain.setTargetAtTime(muted ? 0 : 1, ctx.currentTime, 0.05);
      },
      listener: function (ex, ey, ez, lx, ly, lz) {
        let fx = lx - ex, fy = ly - ey, fz = lz - ez;
        const d = Math.sqrt(fx * fx + fy * fy + fz * fz) || 1;
        const back = Math.min(d, cfg.earDist) / d;          // from the look-at point back towards the eye
        ear.x = lx - fx * back; ear.y = ly - fy * back; ear.z = lz - fz * back;
        const h = Math.sqrt(fx * fx + fz * fz);
        if (h > 1e-3) { ear.rx = fz / h; ear.rz = -fx / h; }   // right = up x forward (left-handed, y up)
        ear.set = true;
      },
      frame: function (gameDt) {
        if (ended.length && opts.onEnded) {
          for (let i = 0; i < ended.length; i++) if (ended[i] > 0) opts.onEnded(ended[i]);   // (negative: the mixer's own voices)
          ended.length = 0;
        }
        if (!running()) return;
        const t = ctx.currentTime;
        let virtual = 0;
        voices.forEach(function (v) {
          if (v.src) {
            const sp = spatial(v);
            v.sg = sp[0];
            v.gain.gain.setTargetAtTime(level(v) * sp[0], t, 0.03);
            if (v.pan) v.pan.pan.setTargetAtTime(sp[1], t, 0.05);
            if (v.loop && level(v) * sp[0] < 0.002) detach(v, true);   // inaudible loop: virtual again
          } else if (v.loop) {
            virtual++;
          }
        });
        if (virtual && (api._n = (api._n || 0) + 1) % 6 === 0) startLoops();
      },
      volume: function (audio, music) { /* the engine's settings sliders: the page has its own control */ },
      music: function (name, repeat, fade) { /* the page's music is the mixer's own (startMusic) */ },
      stopMusic: function (fade) {},

      // ---- the page's calls ----------------------------------------------------------------------
      // Fetch the sound pack (call when the level runs; before that the bandwidth is the game's).
      preload: function () { fetchPack(); },
      // Switch the sound on (call from a user gesture) or off. -> a promise of the context state.
      enable: function (on) {
        wantOn = !!on;
        if (!manifest) return Promise.resolve('none');
        if (!on) {
          if (ctx && ctx.state === 'running') return ctx.suspend().then(function () { refresh(); return ctx.state; });
          refresh(); return Promise.resolve(ctx ? ctx.state : 'none');
        }
        if (!ctx && !buildGraph()) return Promise.resolve('unsupported');
        fetchPack();
        const p = ctx.state === 'running' ? Promise.resolve() : ctx.resume();
        // resume() stays pending without a gesture: report 'suspended' after a moment instead of hanging
        return Promise.race([p, new Promise(function (res) { setTimeout(res, 400); })]).then(function () {
          refresh(); return ctx.state;
        });
      },
      isOn: function () { return !!running(); },
      // Hidden tab: the game stops, so the loops must too.
      pageHidden: function (hidden) {
        if (!ctx || !wantOn) return;
        if (hidden && ctx.state === 'running') ctx.suspend();
        else if (!hidden && ctx.state === 'suspended') ctx.resume();
      },
      // A short non-positional sound of the page's own (stingers): a SoundType id of the pack.
      stinger: function (snd, gainDb) {
        if (!running() || !buffers[snd]) return;
        const src = ctx.createBufferSource(), g = ctx.createGain();
        src.buffer = buffers[snd]; g.gain.value = dbToGain(gainDb || 0);
        src.connect(g); g.connect(master); src.start();
      },
      fadeMusic: function (toGain, seconds) {
        if (musicEl) musicEl.gain.gain.setTargetAtTime(toGain, ctx.currentTime, Math.max(seconds, 0.05) / 3);
      },
      // Test drivers: record the mix (what goes to the speakers) as PCM. stopCapture() -> {rate, channels: [Float32Array x2]}.
      startCapture: function () {
        if (!ctx || capture) return false;
        const node = ctx.createScriptProcessor(4096, 2, 2), chunks = [[], []];
        node.onaudioprocess = function (e) {
          for (let c = 0; c < 2; c++) chunks[c].push(new Float32Array(e.inputBuffer.getChannelData(c)));
        };
        const sink = ctx.createGain(); sink.gain.value = 0;
        ceiling.connect(node); node.connect(sink); sink.connect(ctx.destination);
        capture = { node: node, sink: sink, chunks: chunks };
        return true;
      },
      stopCapture: function () {
        if (!capture) return null;
        const c = capture; capture = null;
        ceiling.disconnect(c.node); c.node.disconnect(); c.sink.disconnect();
        const join = function (parts) {
          let n = 0; parts.forEach(function (p) { n += p.length; });
          const out = new Float32Array(n); let o = 0;
          parts.forEach(function (p) { out.set(p, o); o += p.length; });
          return out;
        };
        return { rate: ctx.sampleRate, channels: [join(c.chunks[0]), join(c.chunks[1])] };
      },
    };
    return api;
  }

  window.ACSound = { create: create };
})();
