/* autocolobot: the trailer (int21). One script for the battle, duel and live pages; the build writes it into the page
 * (make_site.py, make_live.py), so it is no request of its own.
 *
 *   ACTrailer.init({ files, base, button, cardIn, duelUrl, hold, forceCard, noCard, pick }) -> api
 *     files    the build's manifest: { v1080, v720, poster, card, seconds, bytes: { v1080, v720, poster, card } }
 *     base     address prefix of the files ('' = beside the page)
 *     button   the bar's "Trailer" button (shown here, opens the trailer)
 *     cardIn   element for the first visit's card (a corner of the picture), or null: no card on this page
 *     duelUrl  where "Watch a duel" goes; null on the duel page itself (its end buttons: again / back to the duel)
 *     hold     function (on): the page makes its game wait and its sound quiet while the trailer is open
 *     cardWhen function (): true once the card may come (the game runs)
 *
 * Nothing of the video is asked from the server before a click: the <video> element gets its address when the
 * trailer opens. The card's small picture is fetched when the card shows, the large poster with the click.
 * The card: a first visit only, gone by itself after 15 s, never again once it was closed or the trailer opened,
 * and not after three visits that let it pass (localStorage "acweb.trailer"; without storage: this visit only).
 * Closing: the cross, Escape, a click or tap beside the video, the end's buttons.
 */
(function () {
  'use strict';
  const KEY = 'acweb.trailer', CARD_MS = 15000, CARD_VISITS = 3;
  const CSS = [
    '#trl { position: fixed; inset: 0; z-index: 1000; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8px;',
    '  padding: 44px 12px 12px; box-sizing: border-box; background: rgba(4, 6, 10, 0.86); color: #dde3ea; font: 14px/1.4 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;',
    '  -webkit-user-select: none; user-select: none; animation: trlIn 0.18s ease-out; }',
    '@keyframes trlIn { from { opacity: 0; } to { opacity: 1; } }',
    '#trl .box { position: relative; width: min(100%, 1280px, calc((100vh - 110px) * 16 / 9)); width: min(100%, 1280px, calc((100dvh - 110px) * 16 / 9));',
    '  aspect-ratio: 16 / 9; background: #000 center / cover no-repeat; border-radius: 6px; overflow: hidden; box-shadow: 0 8px 40px rgba(0, 0, 0, 0.6); }',
    '#trl video { position: absolute; inset: 0; width: 100%; height: 100%; display: block; background: transparent; outline: none; }',
    '#trl .x { position: absolute; top: 6px; right: 8px; width: 40px; height: 34px; padding: 0; font: 24px/1 sans-serif; color: #fff; background: rgba(0, 0, 0, 0.5);',
    '  border: 1px solid rgba(255, 255, 255, 0.4); border-radius: 6px; cursor: pointer; }',
    '#trl .x:hover, #trl .end button:hover { border-color: #fff; }',
    '#trl .note { margin: 0; font-size: 12px; color: #9aa5b4; text-align: center; }',
    '#trl .end { position: absolute; inset: 0; display: none; flex-direction: column; align-items: center; justify-content: center; gap: 12px; background: rgba(4, 6, 10, 0.72); }',
    '#trl.over .end { display: flex; }',
    '#trl.over video { visibility: hidden; }',      /* (the cut ends on black: the poster stands behind the two buttons) */
    '#trl .end div { display: flex; gap: 12px; flex-wrap: wrap; justify-content: center; }',
    '#trl .end button, #trl .end a { box-sizing: border-box; min-height: 44px; padding: 10px 20px; font: 600 16px/1.3 system-ui, sans-serif; color: #fff; background: #26303d;',
    '  border: 1px solid #66758a; border-radius: 8px; cursor: pointer; text-decoration: none; }',
    '#trl .end .go { background: #1f5a96; border-color: #7db4ee; }',
    '#trl .err { position: absolute; left: 0; right: 0; bottom: 56px; display: none; text-align: center; color: #ffd9a0; text-shadow: 0 1px 3px #000; }',
    '#trl.failed .err { display: block; }',
    '#trl :focus-visible { outline: 2px solid #9cf; outline-offset: 2px; }',
    '#trlCard { position: absolute; right: 10px; bottom: 10px; z-index: 6; display: flex; align-items: stretch; width: min(300px, calc(100% - 20px)); box-sizing: border-box;',
    '  border-radius: 8px; overflow: hidden; background: rgba(8, 11, 16, 0.9); border: 1px solid rgba(255, 255, 255, 0.28); color: #fff;',
    '  font: 14px/1.3 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; animation: trlCardIn 0.35s ease-out; transition: opacity 0.5s; }',
    '@keyframes trlCardIn { from { opacity: 0; transform: translateY(12px); } to { opacity: 1; transform: none; } }',
    '#trlCard.bye { opacity: 0; }',
    '#trlCard .play { flex: 1 1 auto; display: flex; align-items: center; gap: 10px; min-width: 0; padding: 0 6px 0 0; margin: 0; border: 0; background: none; color: inherit; font: inherit;',
    '  text-align: left; cursor: pointer; }',
    '#trlCard .pic { position: relative; flex: none; width: 112px; height: 63px; background: #111 center / cover no-repeat; }',
    '#trlCard .pic::after { content: ""; position: absolute; left: 50%; top: 50%; margin: -9px 0 0 -6px; border-style: solid; border-width: 9px 0 9px 15px;',
    '  border-color: transparent transparent transparent #fff; filter: drop-shadow(0 0 4px #000); }',
    '#trlCard b { display: block; font-weight: 600; }',
    '#trlCard small { display: block; font-size: 12px; color: #aab4c2; }',
    '#trlCard .no { flex: none; width: 36px; padding: 0; border: 0; border-left: 1px solid rgba(255, 255, 255, 0.16); background: none; color: #cdd5df; font: 20px/1 sans-serif; cursor: pointer; }',
    '#trlCard .play:hover b { text-decoration: underline; } #trlCard .no:hover { color: #fff; background: rgba(255, 255, 255, 0.08); }',
    '#trlCard :focus-visible { outline: 2px solid #9cf; outline-offset: -2px; }',
    /* a phone: the card is lower and narrower than a third of the picture either way, so the middle stays free */
    '@media (max-width: 760px), (max-height: 520px) { #trlCard { width: min(250px, calc(100% - 16px)); right: 8px; bottom: 8px; font-size: 13px; } #trlCard .pic { width: 80px; height: 45px; } }',
    '@media (max-height: 520px) { #trl { padding-top: 6px; gap: 4px; } #trl .box { width: min(100%, calc((100vh - 34px) * 16 / 9)); width: min(100%, calc((100dvh - 34px) * 16 / 9)); } #trl .note { font-size: 11px; } }',
    '@media (prefers-reduced-motion: reduce) { #trl, #trlCard { animation: none; transition: none; } }',
  ].join('\n');

  function el(tag, attrs, text) {
    const e = document.createElement(tag);
    for (const k in attrs || {}) e.setAttribute(k, attrs[k]);
    if (text != null) e.textContent = text;
    return e;
  }
  function read() { try { return JSON.parse(localStorage.getItem(KEY) || 'null') || {}; } catch (e) { return {}; } }
  function write(o) { try { localStorage.setItem(KEY, JSON.stringify(o)); return true; } catch (e) { return false; } }

  function init(opts) {
    const F = opts.files, base = opts.base || '';
    if (!F || !F.v1080) return null;
    const api = { open: open, close: close, isOpen: false, state: 'idle', file: null, card: 'none', opens: 0, events: [] };
    const style = el('style'); style.textContent = CSS; document.head.appendChild(style);
    let memo = read(), ov = null, video = null, opener = null, card = null, cardTimer = null;
    const done = function () { return !!(memo.seen || memo.closed); };
    const mark = function (k) { memo = read(); memo[k] = 1; write(memo); };

    // The phone's version: a small screen under a finger, a connection that asks for less, or a screen the larger one
    // would not show a pixel more on.
    function pickFile() {
      if (opts.pick === '720' || opts.pick === '1080') return opts.pick === '720' ? F.v720 : F.v1080;
      if (!F.v720) return F.v1080;
      const c = navigator.connection || {}, dpr = window.devicePixelRatio || 1;
      const small = Math.min(screen.width, screen.height) <= 600 && window.matchMedia && matchMedia('(pointer: coarse)').matches;
      const thin = c.saveData || /^(slow-2g|2g|3g)$/.test(c.effectiveType || '');
      // (the video's box is 1280 px wide at most, but its own fullscreen button fills the screen)
      return small || thin || Math.max(screen.width, screen.height) * dpr < 1600 ? F.v720 : F.v1080;
    }

    function build() {
      ov = el('div', { id: 'trl', role: 'dialog', 'aria-modal': 'true', 'aria-label': 'Autocolobot trailer' });
      const box = el('div', { class: 'box' });
      video = el('video', { controls: '', playsinline: '', preload: 'none', 'aria-label': 'Autocolobot trailer, ' + Math.round(F.seconds || 29) + ' seconds, with sound' });
      const end = el('div', { class: 'end' }), row = el('div');
      if (opts.duelUrl) {
        row.appendChild(el('a', { class: 'go', href: opts.duelUrl, 'data-trl': 'duel' }, 'Watch a duel'));
        row.appendChild(el('button', { type: 'button', 'data-trl': 'close' }, 'Close'));
      } else {            // the duel page: the duel is the one that waits behind the trailer
        row.appendChild(el('button', { type: 'button', class: 'go', 'data-trl': 'close' }, 'Back to the duel'));
        row.appendChild(el('button', { type: 'button', 'data-trl': 'again' }, 'Watch again'));
      }
      end.appendChild(row);
      box.appendChild(video); box.appendChild(el('div', { class: 'err' }, 'The trailer could not be loaded.')); box.appendChild(end);
      ov.appendChild(box);
      ov.appendChild(el('p', { class: 'note' }, 'Made with AI video from scenes of the game.'));
      ov.appendChild(el('button', { type: 'button', class: 'x', 'aria-label': 'Close the trailer', title: 'Close (Esc)', 'data-trl': 'close' }, '\u00d7'));
      ov.addEventListener('click', function (e) {
        const t = e.target.closest ? e.target.closest('[data-trl]') : null, what = t && t.getAttribute('data-trl');
        if (what === 'close' || e.target === ov) close(what ? 'button' : 'beside');
        else if (what === 'again') { ov.classList.remove('over'); video.currentTime = 0; play(); video.focus(); }
        else if (what === 'duel') { api.events.push('duel'); }        // (a plain link: the page goes to the duel)
      });
      video.addEventListener('ended', function () {
        api.state = 'ended'; api.events.push('ended');
        if (document.fullscreenElement === video && document.exitFullscreen) document.exitFullscreen().catch(function () {});
        ov.classList.add('over');
        const first = ov.querySelector('.end .go'); if (first) first.focus();
      });
      video.addEventListener('playing', function () { api.state = 'playing'; ov.classList.remove('failed'); });
      video.addEventListener('pause', function () { if (!video.ended && api.isOpen) api.state = 'paused'; });
      video.addEventListener('error', function () { if (api.isOpen) { api.state = 'error'; ov.classList.add('failed'); } });
    }
    function play() {
      const p = video.play();
      if (p && p.catch) p.catch(function () { /* (no sound allowed without a gesture, or closed meanwhile: the controls are there) */ });
    }

    function open(from) {
      if (api.isOpen) return;
      hideCard(false);
      mark('seen');
      if (!ov) build();
      opener = document.activeElement;
      api.isOpen = true; api.state = 'loading'; api.opens++; api.events.push('open:' + (from || 'api'));
      api.file = pickFile();
      ov.classList.remove('over', 'failed');
      ov.querySelector('.box').style.backgroundImage = F.poster ? 'url("' + base + F.poster + '")' : '';
      if (video.getAttribute('src') !== base + api.file) video.setAttribute('src', base + api.file);
      try { video.currentTime = 0; } catch (e) { /* not loaded yet */ }
      // (inside a fullscreen picture the page's body is not drawn: the trailer goes where the screen is)
      (document.fullscreenElement && document.fullscreenElement !== video ? document.fullscreenElement : document.body).appendChild(ov);
      if (opts.hold) opts.hold(true);
      play();
      video.focus({ preventScroll: true });
    }
    function close(how) {
      if (!api.isOpen) return;
      api.isOpen = false; api.state = 'idle'; api.events.push('close:' + (how || 'api'));
      if (document.fullscreenElement === video && document.exitFullscreen) document.exitFullscreen().catch(function () {});
      video.pause();
      ov.remove();
      if (opts.hold) opts.hold(false);
      if (opener && opener.isConnected && opener.focus) opener.focus({ preventScroll: true });
      opener = null;
    }
    // Keys while the trailer is open are the trailer's: Escape closes it, Tab stays inside it, and none reaches the
    // game under it (this listener is on the window before the engine's are).
    window.addEventListener('keydown', function (e) {
      if (!api.isOpen) return;
      e.stopImmediatePropagation();
      if (e.key === 'Escape') {
        if (document.fullscreenElement === video) return;      // (the browser leaves the video's fullscreen first)
        e.preventDefault(); close('escape'); return;
      }
      if (e.key === 'Tab') {
        const f = Array.from(ov.querySelectorAll('video, button, a')).filter(function (x) { return x.offsetParent !== null; });
        const i = f.indexOf(document.activeElement), n = e.shiftKey ? (i <= 0 ? f.length - 1 : i - 1) : (i < 0 || i === f.length - 1 ? 0 : i + 1);
        e.preventDefault(); f[n].focus();
      }
    }, true);
    for (const t of ['keyup', 'keypress']) window.addEventListener(t, function (e) { if (api.isOpen) e.stopImmediatePropagation(); }, true);

    // Enter or the space bar on a button of ours: the pages' game takes every key press for itself (no click follows)
    function keyPress(b, go) {
      b.addEventListener('keydown', function (e) {
        if ((e.key !== 'Enter' && e.key !== ' ') || e.ctrlKey || e.metaKey || e.altKey || e.repeat) return;
        e.preventDefault(); e.stopPropagation(); go();
      });
    }
    if (opts.button) {
      opts.button.classList.remove('hidden');
      opts.button.addEventListener('click', function () { open('button'); });
      keyPress(opts.button, function () { open('key'); });
    }

    // ---- the first visit's card ----
    function hideCard(fade) {
      clearTimeout(cardTimer);
      if (!card) return;
      const c = card; card = null; api.card = 'gone';
      if (fade) { c.classList.add('bye'); setTimeout(function () { c.remove(); }, 600); } else c.remove();
    }
    function showCard() {
      if (card || api.isOpen || (done() && !opts.forceCard)) return;
      memo = read(); memo.shown = (memo.shown || 0) + 1; write(memo);
      card = el('div', { id: 'trlCard' });
      const b = el('button', { type: 'button', class: 'play', 'aria-label': 'Watch the trailer, ' + Math.round(F.seconds || 29) + ' seconds' });
      const pic = el('span', { class: 'pic' }); if (F.card) pic.style.backgroundImage = 'url("' + base + F.card + '")';
      const txt = el('span'); txt.appendChild(el('b', null, 'Watch the trailer')); txt.appendChild(el('small', null, Math.round(F.seconds || 29) + ' seconds'));
      b.appendChild(pic); b.appendChild(txt);
      const x = el('button', { type: 'button', class: 'no', 'aria-label': 'No trailer', title: 'Close' }, '\u00d7');
      card.appendChild(b); card.appendChild(x);
      for (const t of ['pointerdown', 'mousedown', 'touchstart']) card.addEventListener(t, function (e) { e.stopPropagation(); });   // (not a click on the game)
      const no = function () { mark('closed'); api.events.push('card:closed'); hideCard(false); };
      b.addEventListener('click', function (e) { e.stopPropagation(); open('card'); });
      x.addEventListener('click', function (e) { e.stopPropagation(); no(); });
      keyPress(b, function () { open('card'); }); keyPress(x, no);
      opts.cardIn.appendChild(card);
      api.card = 'shown'; api.events.push('card:shown');
      cardTimer = setTimeout(function () { api.events.push('card:timeout'); hideCard(true); }, opts.cardMs || CARD_MS);
    }
    if (opts.cardIn && !opts.noCard && (opts.forceCard || (!done() && (memo.shown || 0) < CARD_VISITS))) {
      api.card = 'waiting';
      const wait = setInterval(function () {
        if (done() || api.isOpen) { clearInterval(wait); api.card = 'gone'; return; }
        if (opts.cardWhen && !opts.cardWhen()) return;
        clearInterval(wait);
        setTimeout(showCard, 1500);
      }, 500);
    }
    return api;
  }

  window.ACTrailer = { init: init };
})();
