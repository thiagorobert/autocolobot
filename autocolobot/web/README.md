# autocolobot in the browser (WebAssembly)

The same engine as the native runs (Colobot: Gold Edition 0.1.12 + the autocolobot patches),
compiled with Emscripten to WebAssembly and rendering through WebGL 2. Phase (a): the engine
builds for the web, plays a Volcano battle headless under Node, and boots in a browser to its
main loop. Phase (b): rendering on WebGL 2 without errors (shadows, anisotropy, particle fade),
the canvas sized to the page and devicePixelRatio, web settings, and the outcome on the page.
Phase (c): the simulation steps like a native run's (substeps, CBOT instructions scaled to game
time), so battles end as natively; `?variant=`. Phase (d): the page for thiago.pub (loading bar,
fullscreen, hidden-tab pause, variant picker, source and license links, content-hashed files, a deploy
script), and the full stock game at `/play/` (autocolobot mode is now a switch).

Three pages from one `index.html` (the build writes its mode into the page):
- **battle** (`thiago.pub/autocolobot/`): the autonomous Volcano battle (`--runscene missions303
  --autocolobot`), ~8 MB on the wire.
- **duel** (`build.sh duel` → `$BUILD_DIR/duel`; not published yet): the code battle (`codebattle/`), Blue vs Red on the
  stock code-battle map, both teams scripted, ~7.8 MB on the wire. See "The duel page" below.
- **play** (`thiago.pub/autocolobot/play/`): the stock game, menus first, the full stock data (no
  sound pack is separate, below), ~28 MB on the wire.

## Build

Needs an Emscripten SDK (tested with emcc 7.0.3), CMake ≥ 3.14, Python 3 and network access on
the first build (Emscripten ports, PhysFS 3.2.0 source, Boost 1.83 headers).

```bash
EMSDK=/path/to/emsdk BUILD_DIR=/path/outside/git autocolobot/web/build.sh   # engine, data, site, play, duel
autocolobot/web/build.sh engine|data|site|play|duel                         # one step
autocolobot/web/build.sh share; autocolobot/web/build.sh live              # the live page, after duel (below)
autocolobot/web/build.sh replay                                            # the live table after an engine / codebattle change
```

- `engine`: `embuilder build` of the Emscripten ports (once; on an empty cache parallel make jobs
  race for its lock), then `emcmake cmake autocolobot/colobot` + `make colobot colobot-node` in
  `$BUILD_DIR/engine` (niced, `-j$JOBS`, default 4). The Emscripten branch of the CMake build is
  `autocolobot/colobot/cmake/emscripten.cmake`.
  - `colobot.js` + `colobot.wasm`: the browser build.
  - `colobot-node.js` + `colobot-node.wasm`: the same engine for Node, reading the host file system.
- `data`: stages the files a Volcano battle needs (`data-manifest.txt`, the GL 3.3 shaders converted
  to GLSL ES 3.00 by `gl33_to_es3.py`, `volcano-arena/` and the `$VARIANT` overlay, default
  `v5-duo`, without vegetation as run_volcano.sh's default) into `$BUILD_DIR/stage/data`, then packs
  them into `colobot.data` + `colobot-data.js` (Emscripten's `file_packager`). `STAGE_ALL=1` stages
  the whole data dir instead.
  - `VARIANTS` (default `v5-dry-ants v5-aim2 v5-pace`): more variants for `?variant=`. For each, the
    files that differ from the pack (AI scripts, scene, `data.sav`; 30–40 KB) go to
    `variants/<name>.json`, plus `variants/index.json`. Another default: `VARIANT=<name> build.sh data site`.
- `site`: the battle page in `$BUILD_DIR/site` (`make_site.py`): the engine, the pack and the variants
  under content-hashed names (`colobot.<hash>.wasm`, `colobot.<hash>.js`, `colobot.<hash>.data`,
  `colobot-data.<hash>.js`, `variants/<name>.<hash>.json`) and `index.html` with the build manifest
  (`window.ACWEB_BUILD`: mode, commit, hashed names, raw sizes, variants; also in `site.json`), and the
  sizes (raw, gzip, brotli). The page's source link names the commit, so build from a clean tree (the
  step warns otherwise).
- `play`: the full game's data (what the native install has with `TRANSLATIONS=OFF`: ai, fonts, icons,
  models, textures, levels, the English help; no volcano files) packed into
  `$BUILD_DIR/pack-play`, and the page in `$BUILD_DIR/play` (mode play, same engine).

- `sound`: the sound pack and the music into `$BUILD_DIR/sound` (`sound/build_sounds.py`; needs numpy and
  ffmpeg with libvorbis). `site` and `play` ship it if it is there (without it the page is silent).

The native build is unchanged: plain `cmake` never reads the Emscripten branch.

## Sound

The engine's sound interface has a web backend, `colobot/src/sound/websound` (the OpenAL backend and
libsndfile are still not built). It keeps what the game can observe (channel handles, the envelope state
machine of the OpenAL backend) and hands every audible decision to the page's mixer, `acsound.js`
(`Module.acSound`, Web Audio):

```
engine voice -> gain (amplitude curve x distance) -> pan -> category bus -> effects bus --+
music (fetched when the sound is switched on) -> music bus (ducked by explosions) --------+-> master -> limiter -> soft clip -> out
```

- **A click starts it.** Browsers start audio only after a user gesture: the bar's `Sound: off/on` button or
  the stage's "Click for sound" creates/resumes the audio context. The choice is kept (`localStorage`); on a
  later visit the first click or key anywhere brings the sound back. Until then the mixer only tracks the
  looped voices (engines, buildings), so they start in the right state. A hidden tab suspends the context.
- **Loading:** the sound pack (one file: the Ogg Vorbis sounds back to back, their offsets in the build
  manifest, `ACWEB_BUILD.sound`) is fetched once the level runs, so it never delays the start; the music only
  when the sound is switched on. Neither is in the page's first-visit size.
- **The mixer:** ten categories (weapon, explosion, impact, shield, engine, building, creature, human,
  ambient, ui), each with a bus gain, a priority, a voice limit and a minimum interval between two starts of
  the same sound; 24 voices in all, stealing the lowest priority, then the quietest. Explosions duck the music
  (-9 dB, 0.35 s hold). A limiter on the master, then a soft clipper (linear to 0.7, never above 0.98: the limiter's attack let the
  first milliseconds of a blast through, +1.3 dBFS measured). A unit shot down burns instead of exploding (the engine
  starts only the fire loop), so the mixer adds a blast of its own where the fire starts: a kill is heard. Looped voices too quiet to hear give their nodes back
  (virtual voices) and return when they matter.
- **3D:** levels follow the distance to an *ear* placed near the camera's look-at point (at most 28 units
  towards the eye): the autonomous camera flies high, and measured from the eye everything would be far away.
  Full level within 22 units, inverse fall-off, silent beyond 320; pan from the camera's right vector.
- **Determinism:** the backend draws no random numbers and returns what the null backend returns (a valid
  handle from `Play`, `true` from the rest) whatever the audio clock or the mixer does, and the engine never
  reads anything back from the mixer except "voice ended", which only frees the backend's bookkeeping. Checked
  with `COLOBOT_DETTRACE`: Node, seed 1001, the 71,400 `ACDET` steps of a Volcano battle are identical with
  the backend on and with the null interface.
- `COLOBOT_SOUND_TRACE=1`: the backend logs every `Play`, envelope and `Stop` (`ACSND play t=<game-s> id= snd=
  pos= amp= freq= loop=`), and is used headless too (Node), where it is otherwise the null interface.
  `sound/offline_mix.py` renders such a log to a WAV with the mixer's rules.
- Page parameters: `sound=0` (no sound at all), `sound=1` (try without a click; allowed only where the browser
  already lets the site play media), `vol=`, `sfx=`, `music=` (0 = none), `voices=`, `sndlog=1`.
  Test drivers: `acweb.sound` (state, counters per category and sound, voices, music).

### The sounds (`sound/`)

- `synth.py`: original sounds, synthesized at build time (numpy, fixed seeds, so the pack is reproducible and
  nothing binary is committed): the fight's sounds (5 explosions, 5 impacts, the cannon / organic / phazer
  weapons, 5 engines, the shield), the win and defeat stingers, a wind bed, and `duel`, a 69-s music loop
  (112 BPM, D minor). The other 64 sounds are the stock Colobot samples (GPLv3, as the rest of the data).
- `build_sounds.py`: brings every sound to its category's loudness (A-weighted RMS of its loudest 0.3 s) with
  a -1 dBFS peak ceiling, encodes Ogg Vorbis and writes the pack (`sounds.bin` + `sounds.json`) and the music.
  Sizes: pack 1.09 MB (86 sounds), music 0.89 MB, mixer 23 KB raw.
- `analyze.py`: the checks that stand in for an ear. `pack`: per sound loudness against its target, peak,
  spectral centroid, energy shares in five bands, and the nearest other sound of its category (distinctness);
  spectrogram sheets. `mix`: for a recording peak, clipped samples, loudness range, band shares, stereo balance.
- `capture_audio.js`: records what a built page plays in headless Chrome (a real click on "Click for sound"
  starts it; `--gesture none` checks that nothing plays without one) into a WAV.
- Browser support: Ogg Vorbis through `decodeAudioData` (Chrome, Firefox, Edge; Safari from 18.4). An older
  Safari stays silent (each failed decode is logged), the game is unaffected.

## Run

In a browser (any static server; `.wasm` must be served as `application/wasm`, which Python's
`http.server` does):

```bash
cd $BUILD_DIR/site && python3 -m http.server 8000   # then open http://localhost:8000/ (play: $BUILD_DIR/play)
```

The page:
- **Loading:** a progress bar over the engine and the data pack (decoded bytes against their raw sizes,
  so it is right when the server compresses), then a "Loading level…" overlay: the engine loads the
  level inside `main()`, which blocks the page for a few seconds, so start-up is held (a run
  dependency) until the pack is in and the overlay has been painted. The engine calls
  `Module.onLevelLoaded()` when a level has loaded.
  - Levels started from the menu (play mode): the engine calls `Module.onLevelLoading()` first; the page
    shows "Loading level…" and returns true, and the engine loads the level 3 frames later
    (`CRobotMain::ChangePhase`), so the overlay is painted before the load blocks the page (~1 s for
    mission 1-1 on a desktop). A world on screen (a restart, the next mission) is paused meanwhile.
- **A broken connection (2026-12-25, `netFetch` in `index.html`):** a change of network (a phone going from
  Wi-Fi to mobile data, an adapter that comes or goes: Chrome then ends every running download with
  `ERR_NETWORK_CHANGED`) used to end the page at "Could not load the engine: Failed to fetch". Now every file
  the start needs (the engine, the data pack, the two loader scripts, a variant's files) is carried across
  network errors and cut-off bodies:
  - a failed try is repeated after 1, 2, 4, 8 and 15 s, and at once when the browser says `online` again
    (while it says offline the wait is for that, up to a minute); a download from which nothing comes for
    30 s counts as cut. The overlay says "Connection interrupted, trying again…" (or "No connection: waiting
    for it to come back…"), and goes back to the percentage when bytes come again.
  - after the last try: "Connection lost" and a **Try again** button. The downloads wait there, so the button
    (or `online`) goes on from what is loaded; nothing is asked for twice.
  - nothing the page already has is handed to the engine twice: the next try asks for the rest (`Range` +
    `If-Range`) where the first answer was not encoded and named itself (ETag or Last-Modified); otherwise it
    starts the file again and skips the bytes already delivered. **thiago.pub is the second case:** every
    object is stored brotli-encoded, and CloudFront answers a range in *encoded* bytes (checked: `206`,
    `content-encoding: br`, `content-range: bytes 1000-1999/5127886` for the data pack, with any
    `Accept-Encoding`), which a browser cannot decode from the middle. So there a cut file is fetched again
    from its start (at most the 5.1 MB pack); a finished file is never fetched again.
  - a short body is told by the build manifest's sizes (decoded bytes) or an unencoded answer's
    `Content-Length`; the engine's streaming compiler and the pack loader only ever see one unbroken stream
    (the pack loader is Emscripten's and calls `fetch()` itself: the page hands it `netFetch` for the pack's
    URL, and for that alone).
  - an HTTP error is not a network error: a 404 is shown at once ("Could not load the engine: HTTP 404 …",
    with a Try again button that loads the page anew: a deploy in between), with no retry loop; 408, 429 and
    5xx are tried again.
  - the sound pack, the music, a community level pack and Auto's programs use the same fetch, but their
    last try's error is theirs (as before): **a missing sound pack or music never stops the game**, it runs
    silent (`acweb.sound.state` / `.music` = `error`).
  - the page's own two scripts (`acsound.js`, `accam.js`) are plain tags read before anything else: if the
    network dropped one, it is fetched again and the page starts anew with it (twice at most; nothing big has
    been asked for by then). The live page asks again for its table's script and for the stage's frame.
  - `acweb.net` = `{ state: ok | retrying | offline | failed, interruptions, resumed, restarted, log }` for
    tests; `acweb.fetch` is `netFetch`. The simulation is not touched (the same first steps with and without
    cuts, below).
  - **Test:** `capture/netcut.mjs` (its head lists the cases): a server of its own cuts, stalls, refuses or
    slows the files, as thiago.pub serves them (`--serve s3`), with usable ranges (`ranges`) or without
    (`plain`); Chrome or Firefox, desktop or phone size; every case must end in a running game whose first
    400 simulation steps (`?dettrace=1`) equal the uncut run's. Inside a network namespace
    (`~/orchestrator/topics/autocolobot-graphics/tools/livecheck/netns node capture/netcut.mjs …`) two more
    cases change the network for real (an interface appears and goes; the link down for 10 s).
- **The game's graphics (play mode, 2026-12-22):** the game page runs the duel page's renderer: `look=2`,
  `post=2`, HDR, the quality ladder (it reads frame times only while a level is being played, not in the
  menus or during a load, skips a reading with a hitch in it, and holds its rung while an interface window
  lies over the middle of the picture: the program editor, the SatCom, a menu or dialog over a level; a phone's
  editor covers the screen and the page used to climb to full resolution under it; `acweb.uiCovers`) and the phone preset (start at rung 2,
  1.0 MP). `?look=0&post=0` is the stock picture. No depth of field in the game. The ladder's settings
  (anti-aliasing, shadows, particles' draw share) are set at the first level load and override a kept
  `colobot.ini`; none changes the simulation.
  - **Per-level fit** (`CEngine::AcLookFit`, knob `lk=fit:1` force / `fit:0` never): look 2's own ground,
    sky and lake are made for the duel's tile set (`roca2`/`rocb2`). Only a level on those tiles gets them
    (Terranova). Every other level keeps its own tiles, sky image, planets, clouds, fog colour and stock
    water or lava, under look 2's lighting, with the sky, ground-bounce and shadow tints taken from the
    level's sky and fog colours. Objects: `ackit` parts use the material table; people, ants, plants and
    wood are matte; the rest gets a reduced metal guess.
  - **The Volcano Arena (the battle page, 2026-12-22; `CTerrain::AcArena`, knob `lk=arena:0` never / `arena:1`
    on any map).** The battle's map (relief `relief_volcano_big.png`: a cone in a lagoon inside a ring of
    mountains, the queens on the cone's flat top) is on the green Tropica tiles with a flat green water sheet.
    Look 2 draws it by rules of its own, from where a point lies (distance from the middle, height, slope), not
    from the tiles: basalt, ash, scoria and old flows on the cone; fissures that glow, close on its top and
    thinning out down the flank (HDR, they bloom; knob `lava`, 0 = none); black sand round the lagoon; moss low on
    the cone; grass from the ring's crest outwards; the duel's lake and shore, clearer (the tanks cross on the
    bed); a warm haze in the sky (knob `volsky`, default 0.7, 0 = the duel's sky). At the vent a standing plume
    of ash, embers and an orange light (knob `vent`, 0 = none): their places come from the game time alone,
    nothing is simulated and no random stream is read, so the battle is the same step for step
    (`COLOBOT_DETTRACE`) with and without them. The battle page has the duel's renderer, ladder, phone preset and
    frame pacing; `?seed=<n>` plays the same battle again, `?dettrace=1` prints the trace, `?bench=1` freezes the
    fight at the vent (game-s 214) and has rows for the arena's parts. The page's 15 s intro flight is about 60
    game-s at speed 4: `?intro=0` gives the game times of a headless run.
    The ladder on this page does not read its first seconds (the shaders' first use) and does not step down for
    a slow reading of which over 70 % was spent inside the page: at speed 4 the game itself takes ~38 ms a
    frame on a Moto edge 2022 with the stock look too, and fewer pixels gain nothing there (it had gone down to
    30 % resolution at the same 25 fps; now it stops at rung 4, 50 %, where the picture stops being the limit).
    Round 7 (2026-12-22): the duel and the game have the same reading, with their own answer. A slow reading with
    over 70 % of it inside the page still takes them down, but to the next rung that changes more than the
    resolution (no ambient occlusion, a smaller shadow map, fewer particles, no shadows: fewer draws, which is
    page time), and the resolution stays as it is; where the rungs below only lower the resolution (the low
    preset) nothing moves. A step up never lowers the resolution. Test with made-up readings:
    `capture.mjs --no-shots --query auto=1 --eval capture/ladder-rule.js` (`acweb.ladderFeed(ms, now, cpu)`).
    Round 9 (2026-12-22), all three pages: a rung the page climbed to and had to leave during its trial (the first
    three readings) with a reading far too slow (over twice the frame budget) is **barred**: not tried again in
    this page load (`acweb.ladderBarred`). Before, it was tried again after 20 s, 60 s, 3 min...: a Moto edge 2022
    in a quiet level went up to rung 0 and fell back two rungs 2 s later each time. Under the phone preset the bar
    is also kept for later visits, per page, for a week (`localStorage` `acweb.ladder` = `{ v, sig, bars }`; `sig`
    is the page, the preset and the rungs' names, so another ladder drops it; delete the key to forget). A desktop
    stores nothing (its window changes size). The same test covers it; run it once more with
    `--query "auto=1&quality=phone"` for the stored part (the test uses its own store, never the real one).
    Round 21 (2026-12-23), all three pages, two rules for how a reading is read (test:
    `capture/ladder-reading.js`, run like `ladder-rule.js` on a fresh page load). **A reading is its steady
    frames:** a frame over three times the reading's median (and over 50 ms; at most one frame in eight) is a
    stall, not the rate, and is left out of the frame time and of the page's share; a reading that one frame
    over 250 ms makes up 40 % of is not read at all (the game's rule since round 9, now on all pages). Before, the reading right
    after a sudden slowdown could be "8 frames of 25 ms + one of 817 ms = 113 ms, 13 % inside the page": far too
    slow, two rungs and the resolution, although the page was what was slow (`phonecam.mjs` sideways failed
    about 1 run in 4 on it). `acweb.ladderFeed(ms, now, cpu, frames)` takes the frames one by one for tests;
    `acweb.ladderReadings` keeps the last 120 readings as measured. **The band where neither rule moves**
    (18.5 to 25 ms: a 90 Hz phone missing every other refresh shows 22.2 ms, 45 fps; a Moto edge 2022 sat there
    for 100 s of the duel's first 110): six of the last eight readings there or slower, not the page's own work,
    on a rung the page did not climb to, and the page goes one rung down as a probe. Where
    the next reading is at least a fifth faster it stays (the rung above is left alone for ten minutes, then an
    hour: the step up's own rule); else it is taken back at once and that rung is not probed again in the page
    load. Not under the low preset (its aim is 30 fps).
    Round 41 (2026-12-24): **the flyer flies calmly, and a unit is always in the picture.** The escort flyer's
    program (`volcano-arena/variants/v5-duo/ai/air_support.txt`, `cruise()`) held 7-14 m over the ground under it
    with three fixed jet settings: inside the band it crept up at 0.75 m/s, at the top it fell at 6 m/s, and over
    the lagoon the "ground" was the sea floor. The camera follows this flyer for the first 160 game-s, so the
    picture went up and down with it. Now water counts as ground, it aims at 10 m over the highest surface within
    45 m all round, the jet is in proportion to the error, and the jet is set after `turn()` (CBOT's `turn()` and
    `move()` set it to 0). 12 seeds, while the camera is on the flyer: 10.9 -> 0.7 direction changes of more than
    1 m a minute, fastest sink 6.1 -> 2.3 m/s (`volcano-arena/tools/flyer_bob.py` on logs made with
    `COLOBOT_UNITTRACE=1`, whose `ACTR` lines now end with `g=` the ground under the unit and `my=` its jet wish).
    The three older variants keep their programs (they fly at one fixed height while the camera is on them).
    The camera (`level/autocam.cpp`): the intro is two shots with a cut at 68 % of its length (the island from
    above, down to the queens from 85 m, along to a group of ants from 48 m, both followed while the world runs;
    then the tanks and the flyer at the start, closing in to where the follow camera begins) instead of one flight
    through four points, which showed the ants from 110 m and then bare slope and sea. The follow camera turns to
    the nearest bot after 1 real s without a unit near enough to be made out (a bot or queen within 120 m of the
    eye, an ant within 70 m; `ACCAM keep`, about once a battle), the flyer phase's look-at height follows slowly
    (4 game-s) and its focus lies on the water, not the sea floor. `ACCAM ... unit_in=<frames with one>/<frames>
    empty=<longest gap, real s>`; `ACINTRO end ... unit_in= empty=`. `COLOBOT_AUTOCAM_KEEP=0` is the camera as it
    was. The camera does not change the battle (same trace with either). Seed 1001's trace is 67,638 steps,
    `ab6e410a44aa` (the battle before the calm flyer: 71,406, `25b1b2437ae6`), in Node and in Chrome alike.
    These two sums date from int18 (2026-12-25); before, they read `91dc41914e7d` and `853b51017250`. Reason: an
    object that explodes rides for 20 s on its "part" particle (`CPyro::ExploStart`, `COldObject::PartiFrame`),
    and that particle's wind drift was a draw from the display's random generator (`Math::VisualRand`), whose
    state depends on the camera and on having a window. So an alien egg caught in a queen's explosion lay 0.001
    units elsewhere in Chrome than in Node for those 20 s, and the old sum changed with the camera code
    (`a9aa1e3d7c26` on r41's camera). `goto()`'s obstacle map and flight avoidance read every object's crash
    spheres, dying or not, so this could reach the game. Now a part drifts by the draw's mean
    (`particle.cpp`, `PARTIPART`). Each new trace differs from its old one only in the object hash of the 4,094
    steps while that egg dies; time, `rand=` and the object count are equal at every step, and the 216
    reference duel games have the same referee lines with and without the change.
    Round 6 (2026-12-22): the glow is no longer all over the cone's top. Six lava channels leave the vent and
    run down the fall line, hot at the top, crusting over and going dark on the way, with thin dim cracks
    between them (knob `flows`: their reach, 1 = as designed, 0 = cracks only; `lava` still scales all glow).
    The cone is darker towards the summit with gullies down the fall line, and its flat top is lit as if it
    rose to the vent (knob `cone`, 0 = none), the ground next to the vent as a bowl (knob `crater`): the
    normal is leaned, light only. The plume shows from any distance (a puff past the far plane is drawn at
    it, as much smaller). `?autocam=volcano` (engine `COLOBOT_AUTOCAM=volcano`) is the autocam with the
    arena's framing: where its look-at is on the cone the eye comes down to 10 degrees
    (`COLOBOT_AUTOCAM_SUMMIT_PITCH`), moves back by a third and looks above the fight, so the summit, the
    plume and the horizon are in the frame. Since integration 9 (2026-12-22, the human's decision) it is the
    battle page's default; `?autocam=1` gives the aerial camera of before (page only: the engine's own default
    and the battle's trace are unchanged).
    The simulation step: its collision loop (`CPhysics::ObjectAdapt`) no longer asks `dynamic_cast` about
    every pair of objects nor builds a vector of crash spheres per pair; a battle step costs about half
    (headless battle with `COLOBOT_FIXED_FRAME=1/60`: 75 s to 38 s), the same game step for step.
  - `?scene=missions102` (letters + 3 digits) starts that level at once, without the menus (the engine's
    `--runscene`). `capture/gameshot.mjs` takes pictures of levels or the menu (`--scenes`, `--at`,
    `--mobile WxH@DPR`, `--clicks x:y,...` as fractions of the canvas, `--query`).
- **A phone (play mode):** an on-screen stick (the arrow keys, 8 directions) and six keys (fly up = Shift, fly
  down = Ctrl, Act = Enter, Next = Tab, Cam = Space, Menu = M) lie over the picture while a level is played
  (`?pad=0` none, `?pad=1` on a desktop too). They send the key events a keyboard would; the engine knows
  nothing of them.
- **The game under a finger (play mode on a phone; `?touch=1` / `?touch=0` force it; 2026-12-22):**
  - *Typing.* When the engine gives an edit box the focus (`CApplication::SetTextInput` tells the page) the phone's
    keyboard opens, and closes 200 ms after no edit box has it. The page holds an invisible `<textarea>`; what the
    keyboard does to it (letters, composed words, deletions) goes to the engine as text (`acweb_text` -> SDL text
    input) and Backspace / Enter keys, at most 20 events a frame (the engine's event queue holds 100). A row of keys
    sits on the keyboard's top edge: `{ } ( ) ; = " < > + - * /`, Tab, the four arrows, undo, and "keyboard away". A
    tap in the text puts the caret there, a drag scrolls it (one wheel notch per line), a long press (450 ms) and drag
    selects (the editor's own cut / copy / paste buttons work on the selection; the phone's clipboard is not
    connected). While the keyboard is open the picture moves up so the caret's line stays above the row of keys
    (`acweb_caret`). The editor opens maximized (`editmax`) with a font of ~14 CSS px whatever the quality rung
    (`editfont`, `?edfont=`).
  - *Size.* The engine draws the interface over a 640x480 layout stretched to the window, so sideways on a phone a
    button is wide enough and ~21 CSS px high. The interface now places each top-level control where the page asks
    (`Ui::CInterface`, `interface.h`; at draw, for the pointer and for `acweb_ui_at`), and a text under such a
    placement keeps its place and is drawn in a larger font, never stretched (`CText::AcTextView`):
    - the *HUD* (object bar, map, messages, shortcuts): `uiscale` up and `uiscalex` across, each part holding on to
      its edge or corner. The page asks for slots ~40 CSS px high and the same unit across (`?uiscale=`, `?uiw=`):
      1.35 up and 0.85 across on a Moto edge 2022, so slots are square (40x40) as on a 4:3 screen, and the bar leaves
      more of the world free. The shortcuts grow square too (34x34). Letters: `uitext` (0 = worked out).
    - *menus, dialogs, the SatCom, tooltips* (`uimenu`, `?uimenu=`, default 1.5): drawn as large as the screen
      holds, the same across and up: 1.25 for the screens that take 0.8 of the stock height (their buttons 34 CSS px
      on the Moto), 1.14 for the SatCom. The rows of their lists are at least `uirow` high (`?uirow=`, 40 CSS px),
      inside the height the list had. The main menu has its own layout for fingers (two columns of five,
      `CScreenMainMenu::CreateInterfaceTouch`; the page says so with `Module.acwebTouchLayout`): 44 CSS px buttons.
    - the *program editor* fills the screen and is not placed; its two rows of keys are `edkeys` times as high
      (`?edkeys=`, ~36 CSS px).
    - round 9: the object's bar has no half-high buttons under a finger (`uihud`, `?uihud=0` = stock): the program
      list is one slot high and its five buttons (new, delete, copy, move up, move down) a whole slot each under it;
      the SatCom's two (instructions, help about the object) a whole slot each in place of the sign and two half
      slots. 40 x 40 CSS px in a 915 x 412 window (20 high before). Read when a bar is made (an object selected).
    All 1 (0 for `uirow`) = the original, and a desktop never sets them. The engine's mouse pointer is not drawn.
  - *Tooltips.* A finger does not hover: with `tiphold` the engine shows a tooltip only while `tip` is 1. A button
    waits for the finger: lifted soon it is a click, moved it is a drag, resting 450 ms it shows its tooltip (above
    the finger) and is then no click; the tooltip goes when the finger lifts. What must be held (a key that repeats,
    a slider, a scroll bar: `acweb_ui_at` = 5) is pressed at once.
  - *Upright* the bar's 19 slots share the phone's ~410 px (21 px each): the page says "Turn your phone sideways"
    with two buttons: "Play sideways, fullscreen" (fullscreen + orientation lock, the picture turns without the
    phone) and "Stay upright" (stock layout, none of the sizes above). A layout for upright needs the bar in two
    rows or scrolling sideways: with slots of 40 px it is 650 px wide.
  - *Camera.* A one-finger drag on the world is the right mouse button (turns the camera), two fingers are the wheel
    (zoom; 26 px per notch); a tap is a click. The engine says what is under a finger (`acweb_ui_at`: nothing, a
    control, a scrolling text, an editable text, a control that is held).
  - *Page.* The bar, the note and the sound hint are gone; three buttons top right: pad on / off (kept in
    `localStorage`), sound, and a menu (instructions = F1, the game's menu = Escape, fullscreen, keyboard, source,
    licenses, status). Under a window that reaches the top right corner (a menu's screen, the editor, the SatCom)
    only the menu button stays, on the title's stripes; the pad hides when the game's interface is under it.
  - None of it runs for a mouse and keyboard (`acweb.touch` is null there), nor on the duel and battle pages; no
    setting here reaches the simulation (battle seed 1001: the 71,406 `ACDET` steps identical with and without).
  - Tools: `capture/playdrive.mjs` (a scenario of taps, drags, pinches and typing in headless Chrome as a phone),
    `capture/phoneplay.mjs` (the same on a real Android phone), `capture/playui.mjs` (finds the game's buttons by
    name for both, from `acweb_ui_dump`: every visible control with the rectangle it is drawn in; `capture/README.md`).
  - *The short options* (round 10). Under a finger the game's Options button (main menu, pause menu) opens a panel
    of the page instead of the stock options screens (five tabs; the Game tab alone has 15 checks, two sliders and
    a list, 21 CSS px apart): sound on / off (the page's switch, `localStorage` `acweb.sound`, as the bar's button),
    the sound effects' and the music's volume, tooltips, language, "All options" (the stock screens) and Done;
    every control 44 CSS px high. The engine asks the page where the button is handled (`Module.acwebOptions`,
    `CScreenSetup::AcPageOptions`); the menu stays under the panel. The values are read and set through
    `acweb_option(name, value, set)`: the stock setters, then `CSettings::SaveSettings`, so `colobot.ini` has them
    under the stock keys (`Setup` `AudioVolume`, `MusicVolume`, `Tooltips`; `Language` `Lang`) and a desktop finds
    what a phone chose. A page panel rather than an engine screen: HTML controls are finger-size whatever the
    window's shape (upright too), the engine's layout is 640 x 480 stretched, and the sound's switch is the page's
    already. The language list offers the languages whose texts are in the data pack (`/data/help/<letter>`), and
    the one in force: **the web pack has English only** (no `po/`, one help tree), so the list is shown with
    "English" alone and a line saying so; `?optlang=all` lists the stock eight (the tests). `?uiopts=0`: the stock
    screens. A desktop is not asked (`acweb.openOptions` exists only in the touch layer).
  - **Community levels** (`index.html`, "lv"; game page only). The main menu's **Custom levels** button asks the
    page first (`Module.acwebLevels`; a desktop and a phone alike) and a panel opens over the menu: one row per
    level set of `mods/catalog.json` with `"bundle": true` (title, author, licence, a link to its source), with
    **Get (size)** (the pack is fetched with a percentage, gunzipped, written under `/save/mods/<id>/`: IndexedDB,
    as the saves), then **Play** (`acweb_levels(path, 1, chapter)`: the engine mounts the directory, reads
    `levels/custom` again and opens its own list of custom levels on that chapter) and a x that removes the
    download. "Downloaded levels…" opens the stock screen as before. A pack kept from an earlier visit is mounted
    at start-up (`--mod /save/mods/<id>`), so `?scene=custom<chapter><level>` and a saved game of a custom level
    work after a reload. **The packs are not in the first download:** `make_levels.py` writes one
    `play/levels/<id>.<hash>.bin` per set (gzip of a JSON header and the files; `.bmp` pictures stored as `.png`,
    the web engine reads PNG only) and `site.json` lists them. Only sets whose licence allows passing them on are
    packed; `mods/catalog.md` lists every set found and why the others are left out. `?uilevels=0`: the stock list
    alone. Tests: `capture/scenarios/lv.mjs` (`LVPACK=<id>`; panel, Get, Play, reload, every level started with a
    picture, remove; `LVWATCH=<s>` leaves each level alone that long) and `lvlocal.mjs` (`LVDIR=<mod directory>`:
    a set that is not in the build is written into the test browser's storage and each level started; for "does it
    load" of sets without a licence, nothing is served).
  - Not there: iOS is untried; the phone's clipboard; the stock options' checkboxes and sliders (17-19 CSS px high,
    behind "All options"); a layout for upright.
- **Fullscreen:** the button puts the stage (canvas + overlays) in fullscreen; an "Exit fullscreen"
  button sits in its corner (or Esc). The resize path does the rest.
  - **Keys (play mode):** in fullscreen the browser takes Esc to leave fullscreen, so the game's pause
    menu (Esc) is also on **M** (`INPUT_SLOT_QUIT`'s secondary key, web only; P still pauses without the
    menu). Where the Keyboard Lock API exists (Chromium: Chrome, Edge, Opera) the page also asks for Esc
    in fullscreen: a press opens the menu and holding it leaves fullscreen. A hint says which for 5 s
    after entering fullscreen; the note above the stage lists the keys.
- **Saves (play mode):** `/save` (saved games, the player profile and its progress, `colobot.ini`) is an
  IndexedDB-backed file system (IDBFS, `-lidbfs.js`, `Module.IDBFS`), restored before the engine starts
  (a run dependency; ~0.1 s) and mounted with `autoPersist`: every file written, directory made or file
  deleted there is synced to IndexedDB right after (a saved game, the profile when a level starts or
  ends, the settings). A save of mission 1-1 is ~0.6 MB, nearly all its screenshot (`screen.png` at
  the canvas size). If the browser has no IndexedDB or blocks it (e.g. "block all cookies and site
  data"), the open fails (or doesn't answer in 5 s), `/save` stays in memory and the game plays as
  before without saves; the note says so. Private windows (Chrome incognito, Firefox private browsing)
  have an IndexedDB that lasts until the window closes. The battle page keeps `/save` in memory.
- **Hidden tab:** browsers stop animation frames in a hidden tab, so the game pauses (one frame
  advances at most 0.1 s, so it doesn't jump on return); the page shows "Paused" while hidden or frozen
  (`visibilitychange`, Page Lifecycle `freeze`/`resume`) and "Resumed" briefly after.
- **Variant picker** (battle): v5-duo (the pack) and the `VARIANTS`; picking one reloads with `?variant=`.
- **Source and licenses:** links to the repository at the build's commit and to the Licenses section
  below (GPLv3 §6(d)).
- `mode=play` (from the manifest): no `--runscene`, no `--autocolobot`, stock stepping (no substeps or
  IPF scaling unless `?substeps=`/`?ipf=` ask), no variants.

Page parameters (all optional; the full list is at the top of `index.html`):
`variant=<name>`, `autocam=0|1|volcano` (battle default: `volcano`), `intro=<s>`, `substeps=auto|N`, `ipf=0|1`, `speed=<f>`,
`quality=auto|low|high|phone`, `phone=0|1`, `rung=<n>`, `auto=0|1`, `stats=1`, `bench=1`, `res=WxH` (fixed
resolution), `maxpx=<n>`, `shadows=0|1`, `shadowres=<n>`, `msaa=<n>`, `particles=<f>`, `scale=<f>` (render scale),
`log=0|1`, `loglevel=...`.
`quality=auto` (default) picks the low preset (about 640x360, no shadows, no MSAA, half the
cosmetic particles drawn) when WebGL runs on a software renderer (SwiftShader, llvmpipe), i.e. without a GPU, and the phone
preset (at most 1.0 megapixel) on a phone or tablet.

- The page passes the engine its command line in `Module.arguments` (battle: `--runscene missions303
  --autocolobot --datadir /data --savedir /save --windowed --resolution <W>x<H> -graphics gl33`) and the
  autocam, substep, IPF and speed switches as environment variables (below).
- **Autocolobot mode** (`--autocolobot` or `COLOBOT_AUTOCOLOBOT=1`; since 2026-12-09 a switch, before
  always on): `--runscene` loads the volcano save (`savegame/thiago/saveTropica3`) whatever the scene,
  and each level starts the autonomous battle (speed 4, no HUD, cheats, quit at the end), with the
  autocolobot gameplay changes (unlimited flyer range, no reactor heat, rechargeable NuclearCells, no
  underwater explosions). Without it the engine is the stock game: `--runscene <level>` loads that
  level. The native harness (`run_volcano.sh`, `auto.py`, `run_cb.sh`, `saves/manager.py`) sets
  `COLOBOT_AUTOCOLOBOT=1`.
- **Variant:** `?variant=<name>` fetches `variants/<name>.<hash>.json` and writes its files under `/save`
  before start-up. The engine searches the save dir before the data dir (PhysFS), so they replace
  the pack's AI scripts, scene and save. An unknown name starts the pack's own variant.
- **Canvas:** it fills the window below the status line; the engine renders at its CSS size x
  `devicePixelRatio` (capped at `maxpx` pixels, default 2560x1440). On a resize or zoom the page calls
  `Module._acweb_resize(w, h)` (device pixels), which resizes the canvas backing store and the
  engine's viewport through `SDL_SetWindowSize` and the normal resolution-change path.
- **Settings:** before start-up the page writes `/save/colobot.ini` (shadows on, shadow map 1024,
  MSAA 2, particle density 1, terrain shadows off; the rest are engine defaults) and creates
  `/save/savegame/Player` (the player profile's `.gam` files). In play mode a kept `colobot.ini` (the
  player's own settings, from IndexedDB) is left as it is, except for the keys a URL parameter sets
  (`quality`, `shadows`, `shadowres`, `msaa`, `particles`).
- **Outcome:** at the end of the battle the engine calls `Module.onGameResult('WIN'|'LOSE',
  gameSeconds)` (game time since the level loaded); the page shows it over the canvas, then `Module.onExit(code)` fires (code 0 either
  way). Test drivers can read `window.acweb` (`state`, `result`, `gameSeconds`, `exitCode`, `size`,
  `levelLoads`, `storage` {state: indexeddb|unavailable|off, files, bytes, restoredFiles, syncs, error},
  `fullscreen`, `escLocked`).
- No COOP/COEP headers are needed: the build has no threads.

Headless under Node (the simulation only, as fast as it goes):

```bash
mkdir -p run/save && cd run
node $BUILD_DIR/engine/colobot-node.js --runscene missions303 -headless \
  --datadir $BUILD_DIR/stage/data --savedir save --loglevel info 2> game.log
```

It exits with the game's exit code. Engine environment switches (all off natively by default, except the fixed step in autocolobot mode and the clock carry):

| Variable | What | Page |
|---|---|---|
| `COLOBOT_SUBSTEPS=N\|auto` | split each frame's simulation update into N substeps (`CApplication::UpdateSimulation`): each is a whole stock update (EVENT_FRAME + `CEngine::FrameUpdate`) with 1/N of the time; render once. `auto`: ~`COLOBOT_SUBSTEP_TARGET` (0.0056, a native headless step) game-s each, at most `COLOBOT_SUBSTEPS_MAX` (12), within `COLOBOT_SUBSTEP_BUDGET_MS` (9) of wall time per frame (about 10 at 60 fps on a desktop CPU: ~0.9 ms each), but never a step coarser than `COLOBOT_SUBSTEP_MAXSTEP` (0.067, phase b's 60-fps step; 0 = off), even over the budget | `substeps=` (with `step=auto`: auto) |
| `COLOBOT_IPF_SCALE=1` | CBOT instructions per (sub)step × max(1, step / `COLOBOT_IPF_REF`), REF 0.005 game-s (v5-duo native headless: ~760 fps × speed 4) | `ipf=` (with `step=auto`: 1) |
| `COLOBOT_SPEED=<f>` | game speed of autocolobot mode (default 4) | `speed=` (default 4; with `step=auto` 2 on the low preset, i.e. no GPU) |
| `COLOBOT_FIXED_FRAME=1/60` | every frame advances 1/60 s of real time instead of the clock's: Node then steps exactly like a 60-fps browser, at full speed | — |
| `COLOBOT_SEED=<n>` | seed `rand()`. With `COLOBOT_FIXED_FRAME` and a fixed `COLOBOT_SUBSTEPS` (not `auto`, which follows the wall clock) a seeded game replays exactly, so batches can be seed-paired. Unset (2026-12-11; before: the clock, and only with the fixed step): in autocolobot mode, and in the stock game with `COLOBOT_FIXED_STEP`, the seed comes from OS entropy (`std::random_device("/dev/urandom")`: natively the device, in wasm `getentropy()` = `crypto.getRandomValues`; failing that the library's default source, then the clock, logged `(from the clock)`), in [1, 2^31 − 1]; the start-up log names it, `Random seed: COLOBOT_SEED=<n> (from entropy)` (or `(from COLOBOT_SEED)`). On the fixed step `COLOBOT_SEED=<n>` replays that game; on the variable step frame-timing jitter still varies it. The stock game on the variable step (/play) stays unseeded, as stock. **Since 2026-12-12 the seed is `rand()`'s stream from the mission's first simulation step:** that step re-seeds `rand()` with it, before anything in the step draws (log: `Random seed: rand() re-seeded with <n> at the mission's first step (t=…; <k> draws before it)`), so start-up, menus and loading no longer shift the mission's numbers. And the visual effects draw from their own generators (`Math::VisualRand`, seeded from it at the same step), never `rand()`: the particle simulation, interface glints, camera shake, lava vapours, and the ray particles' texture pick (per drawn frame). Their draw counts depend on the display (one smoke particle living a step longer in a game with a window shifted the game's and CBOT's `rand()` by one draw per step), so before this a windowed game and a headless game with the same seed parted (codebattle README §4l); now they are the same game (`COLOBOT_DETTRACE`: `rand()` count and object hash identical at every step). Seeds from before 2026-12-12 don't replay their old games on this engine. Still shared: game-code effects whose number of draws follows the particle-density setting (`Setup/ParticleDensity`), so keep it at the default to compare games. Before 2026-12-09 the same seed diverged after ~4 game-min: the pyro effects were kept in a `std::set` of pointers, i.e. processed in heap-address order, and each draws `rand()` (now a list in creation order) | — |
| `COLOBOT_FIXED_STEP=<game-s>` | **the fixed step** (2026-12-10): every simulation step is exactly that much game time, whatever the frame rate. **Use 0.0048828125** (5/1024, about a native headless step), **not 0.005**: a step that divides 0.05 s made every `fire(0.05)` burst end before its first bullet (stock `CTaskFire` emits once its time reaches 0.05 but ends when its progress reaches 1, and ten float steps of 0.005 sum to 0.04999999), so v5-duo's tanks never fired (Node: 0 W / 6 L at 0.005, 5 W / 1 L at 0.0048828125, 6 W / 0 L variable). Since phase f `CTaskFire` emits such a burst's pending bullet at its last step ("a fire() always fires"; `ACFIRE … empty=0 late=<n>`), but longer bursts still lose a bullet at such a step; the log warns about it. Each frame adds real time × speed to an accumulator and runs as many whole steps as fit (one stock update each, CBOT's 100 instructions per step); the remainder waits for the next frame, so a fast frame may run none. More than `COLOBOT_FIXED_STEP_MAX` (60) steps in a frame, or more than `COLOBOT_FIXED_STEP_BUDGET_MS` of wall time (0 = no budget), and the rest of the frame's game time is dropped: a machine too slow for the speed runs in slow motion, the same game. Under it the autocam intro runs on game time, W4 (the debug menu's per-frame terrain pick skipped while the menu is closed) is on natively, and an unseeded game gets a seed from OS entropy (logged; `COLOBOT_SEED=<it>` replays it; see `COLOBOT_SEED`). Same seed and binary: the same game at any frame rate (Node: identical per-step traces at 1/60-s, 1/200-s and free-running frames). **Default (phase f): 0.0048828125 in autocolobot mode** (`COLOBOT_AUTOCOLOBOT=1` / `--autocolobot`), off in the stock game; `COLOBOT_FIXED_STEP=0` switches it off (the variable step). The start-up log names the step and its source: `Fixed simulation step: 0.0048828125 game-s, …; source: default (autocolobot mode)` (or `env (COLOBOT_FIXED_STEP=…)`, or `off, the variable step; source: off (…)`) | default `step=0.0048828125`, `stepms=35` (battle); the duel also sets `COLOBOT_FRAME_CAP_MS=250` (`framecap`: the longest real time one frame stands for; 100 before, so under 10 fps the game ran in slow motion while the sound did not), `COLOBOT_FIXED_STEP_MAX` to match and `COLOBOT_FIXED_STEP_BUDGET_SHARE=0.5` (`stepshare`: the steps may take that share of the frame's real time, where 35 ms is less): full speed down to 4 fps, the same game (measured with `capture.mjs --frame-delay`, `--state-at`); `step=auto\|off` pass `COLOBOT_FIXED_STEP=0` |
| `COLOBOT_CLOCK_CARRY=0` | **on by default everywhere** (2026-12-10; stock game and /play too): the game clock CBOT's `abstime()` reads (`m_gameTime`, a float) carries its float rounding from step to step (a compensated sum), so it is the float nearest the exact sum of the steps, off by at most half its resolution, never more. The stock float sum rounds every step and the errors pile up: at the old volcano save's start (t = 4761 s, 2^-11-s resolution) a constant 0.0052-s step ran `abstime()` 3.3% fast, 0.005 2.4% slow. It changes nothing but `abstime()`. `0` switches it off (the stock float sum). The start-up log says `Game clock: carry on (exact sum of the steps); source: default` (or `carry off …; source: env (COLOBOT_CLOCK_CARRY=0)`); `ACSTATUS … clk=<ms>` is `abstime()` minus the exact sum since the level loaded. Since 2026-12-10 the volcano saves also start the clock at 0 (`gametime=0`), not 4761 s | — |
| `COLOBOT_MAX_FPS=<n>` | native: at most n frames per real second (sleeps after the render), e.g. 60 to pace a headless game like a 60-Hz display | — |
| `COLOBOT_UNITTRACE=1` | log only (12-22): every 20 steps one `ACTR` line per bot (position, heading, motors, speed, the task in the foreground, goto's phase and path point, load) and one `ACHIT` line per collision; read by `codebattle/tools/pauses.py`. The game is the same game. |
| `COLOBOT_DETTRACE=1` | log only: one `ACDET` line per simulation step (step, game time, `Math::Rand` calls so far, a hash of every object's state, a hash of the particles), to check that two runs are identical (`cmp`) and find the step where they part. Since 2026-12-12 `rand=` counts from the mission's first step (the re-seed; so it is the index into `srand(seed)`'s stream), and `vrand=` (at the end) counts the visual effects' draws (`Math::VisualRand`). A windowed and a headless game with the same seed match in `t rand objs h`; `parts ph vrand` may differ (the particles are visual). `COLOBOT_DETTRACE_DUMP=<from>:<to>` (2026-12-12, with `COLOBOT_DETTRACE=1`): at those steps also the camera and the step event's mouse and motion input (`ACDETC`), every object with its motor command, program/task state and gun goal (`ACDETO`) and every particle (`ACDETP`), to see what differs where two runs part | — |

Why: at 60 fps × speed 4 a frame is 0.067 game-s, against ~0.005 natively headless. Bullets then
jump 13 units per step past hit radii of 5, and CBOT runs a fixed 100 instructions per frame,
i.e. ~13× fewer per game second. The browser log line `ACWEB fps= step= sub= sim= simms= ctl= eng=`
shows the frame rate, game-s per frame, substeps per frame, game-s per substep and the wall ms per
substep (controller / engine).

Equivalence batches (Node, fixed frame, seeded), as phase (c) ran them:

```bash
COLOBOT_FIXED_FRAME=1/60 COLOBOT_SUBSTEPS=3 COLOBOT_IPF_SCALE=1 COLOBOT_SEED=1001 \
  COLOBOT_AUTOCAM=1 COLOBOT_AUTOCAM_INTRO=0 node $BUILD_DIR/engine/colobot-node.js --runscene missions303 \
  -headless --datadir $BUILD_DIR/stage/data --savedir save --loglevel info 2> game.log
python3 autocolobot/src/excite.py game.log
```

Settings come from `colobot.ini` in the save dir (`--savedir`;
on the web `/save/colobot.ini`, which a page can write before the engine starts); without one the
engine uses its defaults. The log file goes to `./saves/log.txt` under the working directory.

## The duel page (2026-12-19)

`build.sh duel` stages `data-manifest-duel.txt` (its big opaque textures as 256-colour PNGs: `opt_textures.py`, needs
Pillow, `OPT_TEXTURES=0` = off; 9.8 → 6.8 MB on the wire) plus what `codebattle/tools/install_cb.sh` installs (the save, the
level, `ai/cb_*.txt`) and writes the page (mode duel) to `$BUILD_DIR/duel`. `DUEL_VARIANT` (default `quick-A1`, Blitz
vs Hawk with pre-built bases) is the pack's game; `DUEL_VARIANTS` (`quick-B1 quick-CA quick-BC quick-RA quick-BR quick-RC stock-A1`; R = Rush, 12-22) are offered
with `?variant=` (only their `data.sav` differs).

- **The long map** (2026-12-23): `?map=long` plays the game asked for on the long map (`codebattle` level005: the
  bases 170 m apart instead of 80, an open middle way, a ridge on each side, a valley behind each ridge; the north is
  the south's mirror image), and the picker lists every game a second time as "Long map: ...". It is the variant
  `long-<name>` (`DUEL_LONG_VARIANTS`, default: the long twin of every stock-map game; `""` = none). What the long
  games share (the level's three files and the programs with the map's numbers, `codebattle/README.md` §4s) is one
  file, `variants/long-base.json` (66 kB on the wire), fetched with the first long game; each game's own JSON is
  its save (a variant file may name a `base`, which the page writes first). The pack itself is unchanged: the
  default game and every stock-map game load the same bytes as before. Reference views:
  `capture/shots-duel-long.json` (`capture.mjs --shots`).
- **The featured game** (int19, 2026-12-25): an address that names no `variant`, `seed`, `map` or `bench` plays
  `DUEL_FEATURED`, not the pack's game with a new seed: since r44's programs Hawk wins Blitz v Hawk at about 150 s
  on every seed. int20 (2026-12-26, the public rules of `codebattle/rules/default`): `quick-BR:2108`, Hawk v Rush on
  the river, Blue wins at 411.5 game-s: a flyer and a tracked gun destroy each other at 1:41, a ground fight at
  3:10, a second flyer at 5:09, the guns again at 5:31. (int19's `quick-RW:2103` is a 200 s game under these rules.) `DUEL_FEATURED=""` = as before. An address that names a variant or a seed plays what it did; "Watch
  another duel" stays in the featured pairing with a new seed. Reference views: `capture/shots-featured.json`
  (`capture.mjs --no-seed`, so the address under test names no game).
- **Seed:** `?seed=<n>` (`COLOBOT_SEED`); with a variant and no seed the page draws one and shows it. On the fixed step the same seed
  replays the same duel on any machine. Speed 2 by default (`?speed=`).
- **Result:** from the referee's log lines (`CBTEAM`, `CBRESULT winner= reason=`): who won and how, "Watch another
  duel" (a new seed) and "Replay this one".
- **The battlefield stays** (2026-12-21): the page sets `COLOBOT_STAY=1`, and at the result the engine no longer quits
  (`CRobotMain::AcStay`): it logs and reports the result at the same step as before, then stops the objects (no object
  updates: no scripts, no physics, no new shots) and keeps drawing at speed 1, so smoke drifts, the water moves, the
  director circles the winners one after the other (`CDuelCam::Finale`, 13 s each), and the free camera can fly over the final scene or follow a unit. The result overlay gets a third button,
  "Fly over the battlefield", and shrinks to a card in the top right corner after 7 s or when the camera is taken.
  `acweb.state` stays `running` (`acweb.result` and `acweb.stayed` are set; `Module.onExit` is not called). `?stay=0`
  = quit at the result, as before. Other pages and the native game: unchanged.
- **Camera:** `level/duelcam.cpp` (`COLOBOT_AUTOCAM=duel`): establishing shot, base orbit, chase, over-the-shoulder
  duel shot, aftermath hold; cuts on contact, on a hotter fight and on a death; swings around buildings in the way.
  `?autocam=0` = the referee script's `camerafocus()`.
- **Free camera** (`accam.js`, 2026-12-20): **Tab** (or the bar's Camera button, a gamepad's A, a double-tap) takes the
  camera from the director, exactly where its view is, and gives it back (the director then glides from the free view
  to its shot: `CDuelCam::GlideFrom`). Keyboard: W A S D / arrows fly along the view, Q / Shift down, E / Space up,
  F jumps to the nearest fight (again within 6 s: the next one; `CDuelCam::Fights`), `?` shows the controls panel
  (it also shows at the take-over, and fades). Mouse: drag to look, a click captures the pointer (Esc frees it), the
  wheel sets the fly speed (3-240 m/s, 22 at first). Gamepad (the browser's Gamepad API, polled every frame): left
  stick fly, right stick look, LT / RT down / up, A toggle, Y fight, LB / RB speed, Start the panel; radial dead zone
  0.18. Touch: one finger looks, two fingers dragged fly, a pinch flies forward / back (following: closer / further),
  a double-tap toggles; a touch-only device gets a controls panel with the finger gestures only. The eye stays 1.6 m
  above the ground and the water, under 220 m and 6 m inside the terrain's edge (a view taken over beyond a limit is
  not snapped back, but one above the ceiling sinks to it). The camera moves in real time, whatever the game's speed.
  `?freecam=0`: none.
  Flying high (2026-12-21): the free / follow camera sees 1300 m (`acweb_deepview`, eased; `?view=<m>`; the director's
  shots see 600 m, and the map is 800 m square), and below the horizon the sky pass paints a sea around the map's rim
  (`fs_post_sky.glsl`: the lakes' colour, haze and fog range). On the slow quality rungs it is bounded: 600 m from
  rung 3 down and without a GPU (1300 m from a corner at the ceiling = 1290 draw calls instead of 830). The ceiling is
  220 m on every rung since 2026-12-21: look 1 and a page without post-processing (rungs 6-8, no GPU) get the sky
  pass's plain form (a gradient from the level's fog colour at the horizon, the sun, a flat sea; no clouds, no noise:
  no cost measured in the 6x-throttled phone window) where the level's image and cloud layer were drawn, which from
  above are a disc of cloud in a void. Only with `lk=sky:0` or `look=0` it stays under 72 m and 30 m inside the rim.
  **Follow a unit** (2026-12-21): a click or a tap on a bot or a building (also with the automatic camera), **N** (the
  unit nearest the middle of the view; again: the next bot, **B** the previous one; Blue first, by id) or the pad's X
  (then LB / RB, d-pad left / right). The camera glides onto an orbit around the unit and stays on it: look input
  (drag, right stick, one finger, A / D) turns the orbit, the wheel, W / S, the triggers, the left stick and two
  fingers zoom (4-110 m, 9 at first; a building: x 2.4), Q / E lower and raise it. The chip names the unit in its
  team's colour with its shield. **Esc** (pad B) lets go: the free camera flies on from that view; **Tab** gives the
  camera back to the director. A followed unit that dies: the camera holds for 2.4 s, then is free.
  **C** rides behind the followed bot: the orbit turns with its heading (look input then looks around from there);
  C again = the free orbit.
  **Game speed:** `-` / `+` (d-pad down / up) step the duel through 0.25, 0.5, 1, 2 (the page's default), 4: slow
  motion for a firefight, fast forward for the build-up. On the fixed step the duel is the same at any speed.
  **Remembered** in `localStorage` (`acweb.cam`): the fly speed, the follow distance and that the controls panel has
  been shown (after the first time a take-over shows a one-line hint instead; `?` always shows the panel). Without
  storage everything works from the defaults.
  **Gamepads:** one pad drives the camera: the one a button was last pressed on, or whose left stick was pushed from
  rest (a device that only reports odd resting axes never takes over). `mapping === "standard"`: the W3C layout. Any
  other pad is handled conservatively: the left stick (axes 0 / 1) and buttons 0-5 work at once; the other axes only
  once they have shown what they are (a stick rests at 0, a trigger axis rests at -1 and reads 0 until first touched):
  triggers on 2 / 5 -> right stick 3 / 4 (Linux raw xpad / DualShock), triggers on 3 / 4 -> right stick 2 / 5
  (DirectInput), sticks on 2 / 3 -> buttons 6 / 7 as triggers. The controls panel says which. `?paddebug=1` shows
  what every connected pad reports (id, mapping, axes, buttons down, the layout in use): the first thing to open
  when a real pad misbehaves.
  **Watch-only:** the duel page sets `COLOBOT_INPUT=0`, and the engine then drops every keyboard, mouse, joystick and
  touch event (`CApplication`'s event loop), so nothing typed or clicked reaches the interface or the simulation
  (`?input=1` lets them through, as before). The free camera is the capture harness's pinned script camera
  (`acweb_camera`), render-only; its engine queries are `acweb_camera_get`, `acweb_ground`, `acweb_raydist`,
  `acweb_bounds`, `acweb_fights`, `acweb_camera_handback`, `acweb_units` (each unit with its place on the screen),
  `acweb_unit(id)`, `acweb_stayed`, `acweb_deepview`. Tests: `capture/camtest.mjs` (desktop window, every input) and
  `capture/phonecam.mjs` (phone-sized window: layout, touch, the ladder; `--sweep`: pictures from a list of poses).
  **The view stays with its owner (2026-12-23).** The referee's `camerafocus()` every 8 s selects a unit, and the
  stock engine then puts its camera behind it; a selected unit that explodes switches the explosion camera on. The
  director and the pinned camera took the view back at the end of the same simulation step, but the camera's own
  update ran in between and moved the view part of the way to that unit (the stock camera closes the gap by
  distance^1.5 per step). A frame drawn right after such a step showed it: one frame from another place, then back
  (near the fight a twitch; with the free camera far off, another picture: the "white flashes" over the snow). Now
  `CRobotMain::AcHoldView` puts the camera back on the script view before each of the camera's two updates in a step
  (the one every event gets, the one after the objects) whenever the director (`CDuelCam::OwnsView`) or a pinned
  camera holds it: the explosion camera is switched on after a step's camera work and showed through the first
  update of the next step. Render only. Test: `capture/flicker.mjs`.
- **Look** (duel defaults; the battle and play pages and the native game keep the stock look):
  - `?look=1` (`COLOBOT_LOOK`, `fs_normal.glsl`): hemisphere ambient, warm key light / cool shadows, the scene's negative
    lights no longer black out slopes, highlights and rim light on objects, softer shadows, grass less neon, water with
    ripples / sky reflection / glints, aerial haze. `look=0` = the stock shading.
  - `?look=2` (duel default on the high preset; `quality=low` uses `look=1`): everything in `look=1` is replaced by
    procedural terrain (grass at three scales, rock on steep ground, bump mapping), a shore (sand, wet edge, foam),
    alpha-blended water (sky mirrored by Fresnel, ripples from drifting noise, clear and soft-edged in the shallows; the
    ground under it takes a depth colour and caustics), physically based units (GGX sun highlight, Fresnel sky
    reflection, the models' baked AO; the material comes from a table for the remodelled kit, whose models take their
    colour from flat swatches of one palette texture, `objects/ackit.png`: the swatch a texture coordinate falls in
    names the material, `LOOK_KIT` in `fs_normal.glsl`, in the order of `tools/blender/remodel/kit.py` `PALETTE`:
    roughness, metalness, self-light, coating; no texture fetch, no file. Other textures: guessed from the texel), the look's own sky (`fs_post_sky.glsl`: gradient,
    sun, drifting clouds; the level's image, cloud plane and planets are not drawn), effect lights (up to 8: shots in
    flight and explosions light ground, water and units), tracers, muzzle flashes and, where a unit is destroyed, a
    flash, a shock ring, rising smoke and a scorch mark on the ground (`CPyro::Create` only notes the place:
    `CParticle::AcNoteBlast`). With `post >= 1` a depth pass runs in the middle of the scene (`CDevice::LookDepthPass`, `fs_post_ao*.glsl`):
    ambient occlusion (post 2), soft particles, the water's thickness; post 2 adds depth of field on close shots.
    All of it is draw-only: no particle is created and no random stream is read, so a seed plays the same game.
    Readability for a spectator (look knob `marks`, 0 = off, 0.5 = fainter): a ring in its team's colour on the ground
    under every unit, from 25 m out (full from 70 m; `CParticle::AcDrawMarks`: boxes around the places in one draw
    call, the shader puts the ring on what the depth texture has there, so it follows slopes; on the bed for a unit
    under water; needs the depth pass, so not on the rungs without post-processing); under each shot's tracer a
    longer streak in the shooter's team colour, never thinner than ~2 pixels (who shoots at whom); a rim of
    team-coloured light on the kit's models from 25 m out (the palette's first swatch is the team's colour).
    Hits and deaths: a shot striking home (`CPyro` `PT_SHOTT` -> `CParticle::AcNoteHit`) gives a 0.2 s star flash
    brighter than white, never smaller than ~10 pixels, and a light on what is around it (at most ~8 a second per
    target); a blast on land throws 28 sparks on ballistic arcs (`AcDrawSparks`: one draw call, their places follow
    from the blast's age, nothing is simulated).
    Far ground (look knob `edges`, 0 = off): the stock tiles draw the border between two grounds as one motif of
    teeth and drips, repeated along every ridge. Beyond 110 m (full at 320 m) the terrain shader blurs the tile
    inside its cell of the 4 x 4 sheet (6 more fetches) and draws the border again where that slope crosses a
    noise laid on the world: snow lies in drifts, grass ends in an irregular line.
    Knobs (`?lk=name:0`): `sky`, `depth`, `ao`, `aoradius`, `dof`, `dofradius`, `fxlights`, `fxsmoke`, `marks`, `edges`.
    The rim (look 3, 2026-12-21; web build, drawing only: the relief the game uses is untouched; `lk=rim:0` = as
    before, read at load): the engine raises the map's border to 300 + a random 0..20 units per vertex, which drew as
    a comb of teeth against the sky and, from above, a thin wall standing in the sea. The mesh's crest is drawn
    smoothed along the edge (`CTerrain::AcRenderVector`), a flank of rock is added outside the map from the crest
    down to the sea (`AcCreateSkirt`: four objects, ~13,000 triangles, drawn only while the eye is above 57 m, so the
    director's views do not pay for it), and look 2's ground shader lays the crest's snow by height, slope and noise
    where the tiles' snow ended in one motif of teeth.
    Slopes in the shade (look 3, 2026-12-21; look 2's ground, `lk=fill:0` = as before): a flank the sun does not
    reach had only the sky's light from above, one flat grey with its strata and bumps gone (it read as a smear of
    fog over the mountain). It now gets a weak, neutral fill from opposite the sun (the lit ground across the
    valley), only where the sun does not reach and not on snow. A few operations per ground pixel, no texture read.
    Snow from the air (look 4, 2026-12-21; look 2's ground, `lk=snow:0` = the tiles' snow as before): the stock
    tiles draw the mountains' snow as flat sheets cut with round holes and one motif of teeth. The map lays snow by
    a rule (`TerrainLevel`: above 37.5 m where the ground is not steep, one point in five left out at random: the
    holes); the ground shader now draws that rule per pixel: by height and slope, the line moved by noise at three
    scales, thinning into rock on steep faces, its edge frayed along the level's wind. The tile no longer decides
    the shape (what it drew as snow outside the laid snow is drawn as rock). No extra texture read on the phone
    rungs' path beyond one of the noise texture; the game's ground hardness is untouched (drawing only).
    Three repairs of look 2's ground (look 4, 2026-12-21; each with a knob, 0 = as before). `bumpw`: dark dashes
    along the tiles' edges on grass at sizes without MSAA. The bump mapping's height had a part weighted by how
    much of the tile is grass; along a tile's edge the pixels a derivative is taken with lie over the next tile
    and read its texel, so the weight stepped and the bump saw a cliff. The weights are now kept out of the
    derivative (`LBump3`). `rockedge`: the rock that comes in with the slope did so over a wide band (the slope
    changes slowly up a mountain's foot): a grey haze over the grass below every steep face, which had been taken
    for the shadow map's edge. The same line is now drawn sharp and ragged by noise. `grassfade`: the finest grass
    layers fade out by the pixel's size on the ground, so they do not crawl when the camera moves (mostly a gain
    where the noise is computed, `qterrain:1`; read from the texture it was already filtered by its mip levels).
    `snowform` (default 0.7, 0 = flat as before): from the air a snowfield was one flat white; the wind's ridges
    are drawn in its tone and (stronger) in its bump, and its hollows lean blue.
    The ground's map (look 5, 2026-12-21; `CTerrain::AcCreateGroundMap`, render only): one 512 x 512 half-float
    texture over the whole terrain, made at load from the map's own data, read once per ground pixel (unit 5,
    `uni_LookMap`; `groundmap:0`, read at load = no map). `nmap` (0 = the mesh's normals): the light's normal is
    that of the relief laid smooth (a cubic B-spline through the grid's heights) in place of the vertex normals
    carried across each triangle, which showed the 5 m grid as ribs on snow and smooth slopes; the rules that lay
    rock and snow by the slope keep the mesh's. `grassmap` (0 = the tiles' grass): how much of each tile is grass
    (from the tiles' edge materials, `grassid` = the grass material's id, default 2, blurred) gives the grass its
    place, and its edge is drawn where that crosses a half, moved by noise: the tiles' one motif of teeth up every
    slope is gone. A steep face is then the same rock inside the grass and outside it. With `snow` and `grassmap`
    both on, the far ground's 6-tap blur (`edges`) is not read any more.
    `grassedge` (round 9; 0 = as before), two leftovers of `grassmap`: (1) a steep face inside the grass is drawn
    as rock, and that rock took part of its tone from the tile, which is green there: a pale green wash on the
    rock beside the grass. The tile's green is now replaced by the sheet's mean rock inside the grass too (the
    grass's colour never came from the tile). (2) The noise that moves the grass's line was strong enough away
    from it to cross the half on its own: small rock holes in the grass near the camera. It now fades faster away
    from the line and its metre-size layer is weaker. No texture read added.
    `skyfoot` (round 13; 0 = as before): from high up (as `horizon`: nothing below 60 m over the water) the sky's
    foot is the far air's blue-grey in place of the valley's pale haze, and the sea's last degree goes further
    towards it: the white band between the sea's line and the clouds is gone, the horizon is a soft line. Over
    the volcano the far sea is a warm grey, not the duel's blue.
    `foggrade` (round 13; 0 = the haze by distance alone): the land's haze lies in the valley. Its density falls
    with the height over the floor (the water's level; 1/e at `fogh` metres, default 50): a ridge or a summit
    stands clear of it from any height. Far off (60 m to 350 m) the floor's haze is `fogfloor` times (default 2)
    what distance alone gave; near the camera nothing changes. Two exp() per pixel, no texture read.
    `horizon` (look 5; 0 = as before): from high up the sea beyond the rim faded into the land's fog, white from
    the fog's end out: a band a hand wide under the horizon from 220 m, a wall of fog. With the eye above 60 m over
    the water (all of it from 180 m) the sea drifts to a hazy blue with distance instead, never all the way, and
    ends in a line under the sky's pale foot (`fs_post_sky.glsl`, both the full and the plain sky; nothing changes
    for the land or below 60 m).
    The shore (look 6, 2026-12-21; each with a knob, 0 = as before). `waterz`: the water compared the scene's depth
    with a distance carried by its vertices; a water triangle with a corner behind the camera carries a wrong one,
    so the water next to the camera got a hole with straight edges and a rim of foam. The surface's depth now
    comes from the pixel. `shore`: the foam on the sand was a band half a metre of height wide, so on a flat beach
    metres of white blobs next to the director's camera. Now by the distance along the ground from the wave's
    edge: a bright line where the wave ends, lace thinning out behind it, a little left on the wet sand; its noise
    is read only near the water line (three reads there, none elsewhere; one everywhere before). The lace is cut
    from two fields turned against each other: one alone showed its square cells with the camera at the sand.
    `?bench=1` has a row for each part of looks 3-6 that works per pixel on the phone rungs.
    Contact (look 6; knob `contact`, 0 = off, a number = its strength): the ground darkens under every unit and
    building, so they stand on it; the sun's shadow alone is pale and falls to one side, and at phone size a unit
    seemed to float. In the team rings' draw call (`CParticle::AcDrawMarks`): a box round each of the engine's
    shadow spots (the stock blob shadows' places and sizes), placed through the depth texture; only what lies in
    the ground's plane darkens, not the unit's own body. Fades out from 180 to 260 m and with a flyer's height.
    The boxes (the rings' too) are wound to face inwards and drawn with the usual culling: only their far faces,
    so one shading per pixel, and the same from inside a box. A spot wider than 16 m (a large building's) gets no
    box and none is wider than 14 m: on the Moto edge (Mali-G610) the first form, boxes of up to 48 m drawn on
    both faces, cost 4 fps of 43 at rung 2 (`moto/600-parts`).
    The scorch mark (look 6; knob `scorch`, 0 = as before): where a unit burnt out the ground was one black with
    spikes, an ink splat. Now burnt ground: singed, dried grass in a wide ragged ring, charcoal towards the
    middle, ash in its core, shorter rays. No texture read added.
    Deaths (look 3, 2026-12-21; all render-only, `CParticle::AcNoteBlast` and what draws from it): in the duel every
    unit and building dies by fire (43 seeds played: no explosion-type death), so a death has two beats: it catches
    fire (a fireball brighter than white, sparks, a few pieces thrown, a column of smoke that leans with the breeze
    for as long as it burns) and ~15 s later, burnt out, it goes up (a second fireball, more pieces, the smoke thins
    over the next ~18 s). Pieces follow arcs worked out once and lie where they land; the scorch mark stays. In the
    lake: steam and a ring on the water, no fire. Fireball and smoke of all blasts are one draw call (kind 6,
    colour times alpha), the pieces one (kind 8). `fxsmoke:0` = all of it off, `fxdebris:0` = no pieces.
    Light added to an HDR scene is added plainly (`AcAddBlend`): the engine's screen blend turns negative above white.
  - `?post=2` (look knob `post`, `gl33post.cpp`, `fs_post_*.glsl`): FXAA, bloom, contrast curve, split toning, vignette,
    dither. 1 = grade + vignette only, 0 = off (the low preset). `?lk=name:value,...` sets the other knobs
    (`graphics/engine/look.h`); `Module.ccall('acweb_look', null, ['string', 'number'], [name, value])` at run time.
  - **HDR** (look knob `hdr`, look 2 with `post >= 1`): the scene is drawn into a float target, the shaders stop
    clamping at white (sun highlights, fire, shots, the blast flash, lamps), the bloom takes its light from the real
    values (each tap weighted by 1 / (1 + brightness), so a glint does not flicker) and the final pass applies exposure
    and a tone curve before FXAA and the depth of field: values up to `shoulder` (0.8) pass unchanged, so the palette
    stays as it was; above it they roll off towards white (`exposure` 1.05). `hdr=2` = RGBA16F (the high preset),
    `hdr=1` = R11F_G11F_B10F (the phone preset: 4 bytes per pixel as RGBA8, so the same memory traffic on a tiled
    GPU; no alpha; half a step of noise is added against banding, blue has 5 bits of mantissa), `hdr=0` = RGBA8 as
    before. Needs `EXT_color_buffer_float` (or `_half_float` for RGBA16F); without it, or if the framebuffer is
    incomplete, the engine falls back by itself (log line `Scene framebuffer: ... RGBA8`). Cost: nothing measurable
    (3090 at 3840x2160: 172-185 fps median with hdr 0, 1 and 2; phone window rung 2 with the CPU slowed 6x: 79 fps
    with and without). Not tried on a real phone: `?lk=hdr:0` is the way back.
  - `quality=auto` (duel) moves along a ladder of rungs by the measured frame rate (`RUNGS` in `index.html`; one
    reading per second of frames). A rung is a full set of settings: 0 everything → 1 resolution 75 %, FXAA only (no
    MSAA) → 2 no ambient occlusion / depth of field, shadow map 1024 → 3 resolution 60 %, fewer particles drawn → 4
    resolution 50 % → 5 no FXAA / bloom → 6 look 1 → 7 resolution 40 %, no shadows, no post-processing, no effect
    lights → 8 resolution 30 % (round 13: rung 4 is new, the resolution alone; until then 50 % came with FXAA and
    bloom off, every edge a staircase, and a Moto edge 2022 in the game holds its 90 Hz at 50 % with them on:
    86.5 fps against 87.8, two turns of 18 s each). Low preset (no GPU): resolution 100 / 75 / 60 / 50 %.
    `particles` is the share of the cosmetic particles **drawn** (`CEngine::SetParticleDraw`, 2026-12-21), not the
    engine's particle density: the density sets how many particles are made, each with draws from the game's random
    stream, so lowering it played a different duel on the same seed (seed 1001: Red by KO at 291 s instead of Blue
    at 280.4 s). The page never changes the density now; every rung plays the same duel.
    Down: two readings in a row under 40 fps (30 on the low preset), or one reading under 20 fps (then two rungs at
    once, three under 10 fps). Up: five readings in a row at 54 fps or more; a rung that had to be left is tried
    again only after 20 s, then 60 s, 3 min. A step up is a trial (2026-12-21; a Pixel 8a climbed to rung 0, ran at
    39-46 fps there and stayed, as 40-54 fps moved nothing): a rung climbed to must hold 54 fps; one of the first three
    readings under it takes the step back at once (no new try for 10 minutes; after the second such step back an hour, from the third six hours: round 13, a Moto edge 2022 tried rung 3 every ten minutes for as long as the page was open), later three in a row do. Three of the last ten do too (the same phone dipped to 41 fps every few seconds, never three seconds in a row). A step down that only cut pixels and gained under 5 % is taken back
    (pixels are not what is slow) and the resolution stays. `acweb.autoQuality` lists the steps, `acweb.rung` is the
    rung in use; a setting the URL gives is left alone; `quality=high|low`, `rung=<n>`, `auto=0` and `res=` switch
    the ladder off. Shadows, shadow map size, MSAA and the share of particles drawn change at run time through
    `acweb_setting(name, value)` (`robotmain.cpp`), the look knobs through `acweb_look`.
  - **One program per look level and kind of surface (round 21, 2026-12-23).** The normal shader
    (`fs_normal.glsl`) used to be one program for every look level and every kind of surface (ground, object,
    water, arena...), picked per draw by the uniform `uni_Look`. A Mali-G610 pays for the branches not taken: a
    Moto edge 2022 drew `missions101` at 31-33 ms with every setting off, where the program compiled without look
    2 took 19 ms. Now the same source is compiled once per (level, kind, alpha test on or off) with those as
    constants (`LOOK_LEVEL`, `LOOK_KIND`, `LOOK_ALPHATEST`; `CGL33Device::AcVariantGet`): 11 programs for look 2
    at start-up (compiled side by side, about 0.4 s more load on the phone), others on first use (logged). The
    uniforms live in one table and are sent to a program when it is next used (`AcVariantSync`). The programs
    without alpha test have no `discard`, so a tiled GPU can drop hidden pixels before shading them (the duel's
    wide opening view at rung 2: 15 -> 23 fps). Same picture (reference views: at most 1 level in a few dozen
    pixels). Rung 2 in `missions101` on the Moto: 42 -> 89 fps (the display's cap). `lk=variants:0` = one
    program, as before. (Drawing the terrain near to far on top of this measured no gain and was left out.)
  - **The game's bench (round 21).** `play/?bench=1&scene=<level>` plays the level to `benchat` game-s (default
    4), freezes it and times the rungs and single settings like the duel's bench. `benchprof=1` adds draw calls,
    WebGL calls and the engine's own counters per row (`acweb_perf`); the rows `skip <part>` leave a part of the
    frame out (`lk=skip:<mask>`: 1 background, 2 terrain, 4 objects, 8 water, 16 particles, 32 interface, 64
    planets / clouds / foreground, 128 shadow pass, 256 the whole world): what a part costs on the machine at hand.
  - **Frame pacing (2026-12-21, phone preset; `pace=0|1`).** Measured on a Mali-G610 phone: where the GPU is the
    limit, the browser lets the page queue frames and then blocks it, so 30 frames a second came 11, 11, 11, 56 ms
    apart and read as hitches (51 frames over 100 ms in 40 s). The page puts a fence after every frame and starts no
    new one while three are unfinished: the same 30 fps, evenly spaced (none over 100 ms). `?bench=1` uses the same
    fences for its draw column (one frame at a time, from its start to its fence), holds one fixed camera on the
    fight for all rows, and has a row for each part of look 2 (look knobs `qterrain`, `qbump`, `qshadow`, `qobj`,
    `qwater`, `sky`, `marks`, `edges`, `depth`; `inval` = `glInvalidateFramebuffer` after the scene's resolve and
    before each full-screen pass: no gain measured on that phone).
  - **The ground's noise from a texture (2026-12-21; look knob `qterrain` 2, the phone preset and desktop rungs 3-5).**
    Look 2's ground builds its detail from ~110 hash evaluations per pixel. `fs_post_noise.glsl` draws the same noise
    once into a repeating 512 x 512 texture (no download) and the shader reads it: the same picture in kind (other
    patches), on a Mali-G610 at 0.56 megapixels 55 -> 38 ms of page + GPU work per frame. Desktop rungs 0-2 keep
    the computed noise (their picture is unchanged). `?bench=1&benchbase=<rung>&benchrep=<n>`: the single-setting
    rows from a rung's settings, the list n times over (a phone's readings drift: compare rows measured in turns).
  - **Fewer calls for the same picture (2026-12-21).** Far ground: the terrain's patches (one draw per texture
    each) are also kept joined in blocks of 5 x 5 (`terrain.cpp` `AcCreateBlocks`, web only), and a block is drawn in
    place of its patches while all of it is farther than 300 m (look knob `farblock`, metres; 0 = never): the same
    triangles, one draw per texture for 25 patches. Costs the ground's vertices a second time. An
    object part's model matrix and normal matrix are one uniform array, set by one call (`uni_ModelNormal[2]`).
    WebGL calls per frame at 1080p, high: the firefight 1,656 -> 1,155 (draws 395 -> 289), a corner view of the whole
    map (1300 m) 3,511 -> 1,450 (draws 884 -> 383), the page's work per frame there 1.4 -> 0.7 ms. The reference
    views are the same pixels.
  - **The ground's computed noise only where it counts (2026-12-21; desktop rungs 0-2).** Look 2's ground works out
    the rock's strata and cracks, the snow's drift and the grass blades for every pixel; now only where their weight
    is not zero (pure grass: 48 hash evaluations fewer). The same pixels; GPU-bound (4K, RTX 3090, the firefight):
    935 -> 1,065 frames in 10 s. Not with the noise from a texture: there the skipped reads gained nothing on a
    Mali-G610 (rung 2: 34.1 vs 35.9 ms, six rows each, in turns) and a texture read inside a condition needs its mip
    level given by hand, which changed the grass a little.
  - **Load: no look for an English catalogue (2026-12-21).** The C library tried to open `en_US/.../colobot.mo` and
    `en/.../colobot.mo` for each of the 282 texts the engine asks for while the duel loads (564 failed opens of
    1,581). In English the web build now sets the messages' locale to "C" (`app.cpp` `SetLanguage`).
  - **Phones (2026-12-21).** A phone's screen has more pixels than a 1080p monitor (a Pixel 8: 1080x2400) on a GPU
    many times slower, and the page fills the window. The phone preset (detected: UA client hints "mobile",
    Android / iPhone / iPad in the user agent, or a touch-only small screen; `phone=0|1`, `quality=phone`) caps the
    picture at 1.0 megapixel (`maxpx`) and starts on rung 2 (0.56 megapixel); the ladder takes it up or down from
    there. `stats=1` shows frame rate, frame time, rung, render size and the renderer over the picture; `bench=1`
    times every rung and every costly setting on a frozen moment of the duel and shows the table (its `draw` column
    waits for the GPU after each frame: engine + GPU ms per frame, which a 60 Hz display does not cap; it includes a
    fixed cost of the wait, so compare rows; the picture is hidden while it fast-forwards to that moment) (`capture.mjs
    --bench` runs it headless; `--mobile 412x915@2.625` emulates a Pixel 8's window). The loading overlay stays
    over the first frames after a load (shaders compile at their first draw). The bar wraps on a narrow window.
    First-use hitches (2026-12-21): a unit type's model file was parsed when its first unit appeared (20-60 ms on
    a desktop), and every bot's program was read through a hidden editor that measured the whole text's width
    (20-35 ms). Now `preload-duel.txt` (made by `capture/preload-list.sh`; packed as `preload.txt`) names what to
    load with the level (`CEngine::AcPreload`, +0.1 s; the log says `ACPRELOAD-MISS ...` for anything it lacks), and
    an editor without a size skips the measuring. `capture.mjs --cpu-profile` + `capture/profile.py --hitch <ms>`
    on a build configured with `ACWEB_PROFILING=1` name what runs in a slow frame.
    Particles (2026-12-21): every particle, tracer, smoke and blast sprite was a draw call of its own with two
    matrix uniforms, a quarter of the frame's CPU time. The GL device now holds such quads back and draws them
    together (`gl33device.cpp`: the batch; `batch=0` on the page = one draw each, to compare): 4,300 -> 1,600
    WebGL calls per frame in the firefight.
    Start-up: `acweb.times` (ms since the page opened: downloaded, main, level, shown; `stats=1` shows them). The
    level load was 2.4 s on a desktop, 1.6 s of it the team colours: `CEngine::ChangeTextureColor` converted every
    pixel of 10 object textures x 3 teams to HSV and back. It now works out each distinct colour once (the web
    pack's textures have 256): 1.1 s, the same pixels. Measured with `capture.mjs --discover` (`<file>.times.json`:
    every file open with its time).
    Checked in: Chrome's phone emulation (GPU, software renderer, CPU slowed 6x) and Playwright's Firefox 162 in a
    phone-sized window (`capture/phonetest.mjs`). Not checked: a real phone, WebKit (Playwright's WebKit needs
    system libraries this host lacks).
    Fixed with it: the page changes look knobs at run time through `Module.ccall`, which the engine did not export
    (`EXPORTED_RUNTIME_METHODS`), so every automatic step beyond resolution threw an exception; the published
    `77970ef` page's post-processing step-down never worked.
  - **Weak machines (2026-12-21).** Measured with `capture.mjs --angle swiftshader` (no GPU) and `--cpu-throttle`:
    - The terrain is one strip per texture per patch (`terrain.cpp`, web only; it was one draw per 2x2 squares: 1,741
      of the duel's 1,908 draws per frame). 309 draws per frame now.
    - The normal shader is compiled with the look's code only up to the level in use (look knob `shadermax`, set by
      the page; `#define LOOK_MAX` in `fs_normal.glsl`): a software renderer pays for every branch of a shader, taken
      or not. So the look level can only go down at run time, not up past `shadermax`.
    - Low preset: lit per vertex (look knob `lite`, `#define LOOK_LITE` in `vs_normal.glsl` / `fs_normal.glsl`), incl.
      look 1's ambient and key light; no shadow map code.
    - The look's passes take the render state from the device's own record (`m_acBlend...`), not from `glGet*`: a
      query mid-frame waits for the GPU.
    - SwiftShader, 640x360, 12 cores: 5 → 21-31 fps (31 at 480x270); RTX 3090, high preset, 1080p: 172 → ~430 fps.
- **Capture harness:** `capture/` (reference screenshots at fixed game times with pinned cameras, fps, wire size).
- Cost on an RTX 3090 at 1920x1080 (headless Chrome, uncapped, back to back): 222 fps median with the look, 227 stock.

## The live page (2026-12-23, a prototype: built and served on the LAN only)

`live/live.html`, built by `build.sh live` into `$BUILD_DIR/live`: "autocolobot live", an always-on channel of duels.
Every visitor sees the same match at the same moment, and there is no streaming server: the match on air is a pure
function of the UTC clock, and a duel is the same game for a seed on every machine (the fixed step). The cost per
viewer is the page's own files, once.

- **The schedule** (`live/live-schedule.js`, used by the page and by the tests under Node): `LiveSchedule.create(table)`
  gives `at(ms)` → the match, its phase (`pre` / `play` / `post`) and the game time on air, `match(n)` and `featured(ms)`.
  The table (`live/schedule.json`) is a cycle of matches that repeats from its `epoch` for good; a match's slot is
  `pre` s ("up next", the pick, the countdown; 30) + its play time + `post` s (the result on the battlefield; 20), and
  its play time is `ceil((end + tail) / speed)` s: `end` is the game time of the referee's result line, known in
  advance, `tail` (4 game-s) the engine's own end after it, `speed` the duel page's 2. Matches are numbered from 1.
- **The table** (`live/make_schedule.py`; round 22: matches worth picking a side in, a cycle of about a day).
  `play` plays candidate games headless on the page's own engine under Node (as `codebattle/tools/duel_batch.py`): the
  quick-start games of every pairing of the five hand-written teams, each way round, on both maps (40 games) and the
  evolved teams' four, with the seeds asked for (`--seeds`, `--variants <regex>`; 3 at a time, nice 19). `table` then
  chooses among them, and changes nothing about any team or rule:
  - a *game* (two teams, each on its side, on one map) is shown only if either side can win it: the weaker side wins
    at least 15 % of the games played (`--natural`) and at least three different ones (`--minority`). Of the 44 games, 26
    are left out as foregone conclusions: 19 that went one way in all 12 games played (every game of Hawk against the
    Thieves, of Skyrush against the Thieves or Rush, of Blitz against Hawk on the river map, …) and 7 whose weaker
    side won under 15 % (4 to 15 % of 11 to 48 games);
  - in the table the weaker side of every game wins at least 40 % of its matches (`--share`), and Blue and Red win
    the same number over the cycle;
  - the maps take turns, two matches in a row never have the same two teams, and a team plays twice in a row as
    seldom as can be had (a greedy order, then swaps until nothing improves);
  - the cycle is `--hours` long (25: not 24, so that a viewer who comes at the same hour every day sees other
    matches). One (game, seed) may be shown twice a cycle (`--uses`), the second time at least 30 % of the cycle after
    the first (`--gap`).
  Today: 1,320 games (44 games × 12 seeds, then 36 more seeds of the 22 that had gone both ways; 1,176 of
  them played for this table in about 80 min at 3 jobs on a busy host, 144 taken from int14's replay on the same
  trees), 1,303 with a usable result (9 draws, 8 over 540 game-s), 848 different ones. The
  table is 564 matches of 457 different games over 18 games (11 pairings of teams and map), 25.1 h; Blue wins 282, Red
  282; 282 on each map, 51 with an evolved team; no game's weaker side under 40 % (four games are at 40 : 60, all on the
  long map: Blitz against Hawk and Hawk against Skyrush, each both ways round; the other 14 are 48 to 54 %); the same
  two teams never twice in a row, the same map never; one team in two matches running 86 times of 564 (77 of them
  Blitz, which is in 5 of the 7 long-map games either side can win); 107 games are shown twice, never less than 7.4 h apart; at most three wins of
  one colour in a row. A match lasts 38 to 270 s (mean 110), a slot 160 s.
  int18 (2026-12-25, the calm flyers; both duel rules of int17): `--close <power>` gives a game more of the table's
  slots the closer it was when played (its weight is 2 x the weaker side's part of the games played, to that power;
  0 = every game alike, as before), and the guest matches now count in their map's quota and in the cycle's length
  (in int17 they came on top). Nothing else about the choice changes, and every match is a game that was played.
  The table: 1,128 games played with the unit trace (44 games x 12 seeds, 36 more seeds of the 14 with both outcomes,
  48 more of Hawk v Thieves and Rush v Hawk on the long map), 922 usable (148 over 720 game-s, 58 with a robot stuck
  for 10 s or more); `table --max 720 --close 2 --guests "evo-fleet:15,evo-vanguard:15,evo-dart:15,evo-champions:15"`:
  388 matches of 280 games, 25.2 h, Blue 192, Red 196, 194 on each map. 333 even matches of nine games either side
  wins (int17: five); 203 of them are the three games that were 45 to 55 % when played (Hawk v Thieves on the long
  map, Hawk v Rush and Skyrush v Rush on the river). The 40 % floor lifts the other six, 130 matches: their weaker
  side won 15 to 32 % of the games played and wins 42 to 56 % of the matches shown, so the table is not a measure
  of the teams' odds. 55 guest matches of the evolved teams' four games at their played odds (12:0, 12:0, 0:12, 1:10).
  int19 (2026-12-25, round 44's programs: the cell is made before the unit is ordered, so far fewer units stand
  without one): `table --ceiling` (default 0.5): the side that won fewer of the games played never wins more than
  half of a game's matches shown (int18 showed two such sides at 52 and 56 %); Blue and Red are evened out inside
  that. The table: 1,068 games played with the unit trace (47 games x 12 seeds, 24 more seeds of the 21 that had
  gone both ways), 0 script errors, 981 usable (50 over 720 game-s, 37 with a robot stuck for 10 s or more);
  `table --max 720 --close 2 --guests "evo44-column-sky:10,evo-dart:5,evo-champions:15"`: 422 matches of 345
  games, 25.0 h, Blue 211, Red 211, 211 on each map. 392 even matches of 17 games either side wins (int18: nine),
  their weaker side at 43 to 50 % of the matches shown (17 to 48 % of the games played: still no measure of the
  teams' odds); 30 guest matches at their played odds (0:12, 12:0, 12:0). New on the channel: round 44's evolved
  teams Column, Sky and Bank (Bank v Column, Sky v Bank as even games, Column v Sky as a guest), and Fleet and
  Vanguard in even games against Blitz. Those three teams' games carry the trial rules they were evolved under
  (flycost, latephazer, outboth, towers: `game.json` "rules"; `build.sh duel` writes them into the page's variant
  index, `make_schedule.py` plays under them); every game played for the table was screened by its trace: no
  Phazer and no tower is built in any of the 1,068 (a ResearchCenter in all of Column v Sky and 5 of 36 Bank v
  Column). Left off the page (`DUEL_EVO_VARIANTS` in build.sh): evo-phazer, evo-sentry, evo-tracks, evo40-*,
  evo44-column-sky-long.
  int20 (2026-12-26, the public rules of `codebattle/rules/default`: the Phazer, the towers, the mirrored river map
  and three mended faults are in; every game on the page and on the channel plays them, none names rules of its
  own). The teams are new: Bank, Relay, Fort, Keep, Swarm, Mender next to Sky and Column, chosen in a selection
  round of 176 games (`codebattle/README.md`, int20). `table` has two more tests for an even game: its mirror (the
  sides changed over) must not be one-sided, and both ways round together the weaker TEAM must have won `--pooled`
  (30 %) of the games played; `--natural 0.3` asks the same of each game alone. The table: 1,941 games played with
  the unit trace (108 games x 12 seeds, 24 more seeds of the 25 that had gone both ways, the page's games on their
  own seeds), 0 script errors, 1,721 usable (87 over 720 game-s, 128 with a robot stuck for 10 s or more, 4 draws);
  `table --max 720 --close 2 --natural 0.3 --guests "evo44-column-sky-long:9,t51-keep-fort-long:10,t51-keep-blitz-long:6,long-quick-RB:10,quick-WC:8,evo-champions:8,evo-dart:4,evo-fleet:6,evo47-newcomer-champion:6"`
  (and `--variants` without round 47's two long-map games): 438 matches of 393 games, 25.0 h, Blue 214, Red 224,
  219 on each map. 371 even matches of 21 games, their weaker side at 40 to 50 % of the matches shown and 36 to
  50 % of the games played (int19: 17 to 48 %); 67 guest matches of nine games at their played odds. Hawk v Rush on
  the river is on it no more (Rush wins 9 of 10 as Blue); Hawk plays Rush on the long map as a guest. A Phazer is
  built in 35 matches, a tower hits a robot in 46. Who orders first is the seed's draw (round 50's fixed draws
  are install variables, which a page's game cannot name): Blue in 190 of the 396 matches whose log has both
  draws, Red in 206.
  The Phazer's models: `data-manifest-duel.txt` had only its cannon, so a Phazer was drawn without body and tracks
  and logged four "Could not open file" errors, under Node too, and the missing models change the game: of the 158
  candidate games with a Phazer, played again on the data with the models, 9 end on another line (two with another
  winner). The table is made of the games as the mended page plays them (no log of it has a missing file).
  `schedule.json` (version 2) is `games` (each once: variant, seed, both teams' names and one line on how they play,
  `end`, the winner, the referee's whole `CBRESULT` line), `order` (the cycle: indices into `games`) and `stats` (what
  was played, what was left out and why, the counts per game, team and pairing). `report` prints a table's numbers.
  The page gets it packed (`make_live.py`): every team and game once, a match as one number, the line as a 32-bit
  hash: 20.6 kB of the page's 62 kB (7.8 kB of 21 kB gzipped). Round 17's 96 matches took 50.6 kB (3.3 kB
  gzipped) written out in full; this table written that way would be 298 kB (14.9 kB gzipped).
- **After a change to the engine or `codebattle/`: `build.sh replay`** (= `make_schedule.py replay --out
  $BUILD_DIR/sched`; `engine` and `duel` built first). It plays the table's games again on the checkout, 3 at a time,
  and ends with one line: `replay: identical: all N games of the table end as recorded` (the table then records the
  new trees of `codebattle/` and of the engine's sources, nothing else in it changes: commit it) or `replay: K changed,
  of all N games (...)` with the list, exit 1. `LIVE_UPDATE=1` (`--update`) then writes the new results into the
  table in the old order (the matches after the first changed one start at other times) and prints the new balance;
  `play` + `table` choose anew. It is resumable: the logs of one pair of trees are kept in
  `$BUILD_DIR/sched/<codebattle tree>-<engine tree>/`, so a run stopped by Ctrl-C or a STOP file (`$STOPF`; it says
  `replay: NOT FINISHED`, exit 3) goes on where it was. `--n 30`: a sample. `build.sh live` refuses a table played on
  other trees (`LIVE_STALE=1`: a warning), because the table promises results. The whole table:
  457 games, about 40 min at 3 jobs on a busy host (11 games a minute; `LIVE_JOBS` for more).
- **The stage.** The picture is the duel page itself (`stage.html` in the live site = `index.html` built in duel mode),
  in a frame, one frame per match: `stage.html?variant=…&seed=…&live=<UTC ms of the match's start>`. With `live=` the
  duel page hides its bar and cards and keeps its game on the clock (the block "Live" in `index.html`): before the start
  it waits, frozen on its first steps; more than 3 game-s behind (opened mid-match, a tab that was hidden) it
  fast-forwards at up to 16 times with a third of the resolution and no sound, saying so on the loading overlay; within
  that it runs at twice or half the speed until it is within a tenth of a second. Speed and freeze are the capture
  harness's hooks: the game is not changed. `acweb.live` tells the live page the state, the game time, the lag, the
  counts from the referee's `CBSTAT` lines and the units built and lost. Without `live=` the duel page is as it was.
- **Opened mid-match.** The fast-forward runs at 13 game-s per second on a desktop and 11.6 on a Motorola edge 2022
  (so a match joined a minute in is on the clock after 16 s on that phone, load included). The page estimates it from
  the rate the device showed last time (`localStorage` `aclive.rate`; a first visit guesses 12, a phone 10) and joins
  at once when it is under `?catchup=` seconds (20); otherwise it shows the match on air, a countdown to the next one
  and a button to join all the same.
- **The watcher's page**: a score strip over the picture (both teams, units / buildings / the armed units' mean charge,
  the match clock), the team cards (name, colour, one line of style), a ticker of units built and lost, "up next", the
  last five results, the day's featured duel; the director's camera, with the duel page's free camera behind the bar's
  button, Tab or a double tap; one layout for a desktop, a phone upright (picture on top, panels under it) and a phone
  sideways (the picture fills the screen). No match's length is shown while it runs.
- **Pick a side.** A tap on a team calls the winner: for the match on screen from its countdown until 30 s into it,
  and (round 22) for the next match already on the result card and while the screen waits for the next match (opened
  too late into one to join it). The result card then says "You called it" or "Not this time", and a tally (called n
  of m, the run) is kept in `localStorage` (`aclive.v1`: the last 60 picks and four counters). Nothing to win, nothing
  that looks like points or currency, no reward of any kind, nothing sent anywhere; the page says so under the cards.
  (The research's note on betting: a stake or a prize, even a free extra play, is what would make it a wager.)
- **Sound** starts off: a browser plays none before a tap. The picture says so (round 22): a "Tap for sound" pill in
  its corner for the first 12 s, then its crossed-out speaker alone, until a tap on it (or on the bar's button)
  switches the stage's mixer on; the choice is kept for the following matches' frames and the next visit. Where a
  card reaches the cue's corner (an upright phone: the result with the next pick, the waiting card) the cue moves
  onto the bar's Sound button (the same sign, a bright border), so it never sits on a card and is never missing.
- **The featured duel**: one match per UTC day, the first one of a real fight's length (150–480 game-s, at least five
  units built and four lost) that starts at or after 12:00 UTC. `?match=<n>` plays match n from its start whatever the
  clock says (the same stage on a clock of the page's own, with a banner and "Go to the live channel"); the panel has
  the link and a copy button. **The share image** (`build.sh share` → `$BUILD_DIR/share/share.jpg`, 1200×630, ~105 kB):
  one frame of the duel site rendered at build time by `capture.mjs` (`capture/shots-live-share.json`) with the page's
  name on it (`live/make_share.py`); `build.sh live` copies it under a hashed name and writes `og:image` (with
  `LIVE_BASE_URL` its address is absolute, which link previews need; there is no address yet).
- **The footer** has the GPL's "Appropriate Legal Notices": the copyright line, GPLv3 or later, that the build is
  modified (by "the autocolobot project", 2026), no warranty, the source at the build's commit, the licence's text.
- **Build:** `build.sh duel` (the duel site), `build.sh share` (optional), `build.sh live`. The live site is the duel
  site's files plus `index.html` (the live page with the packed table in it), `live-schedule.<hash>.js`, the share
  image, and one small file (1.9 kB) for each of the table's games the duel site does not offer: the pairings the
  other way round (`build.sh live` makes them as `duel` makes its own and adds them to the stage's list; the duel
  page's picker stays as it is). The first download is the duel page's 6.4 MB.
- **Tests** (`capture/livetest.mjs`, headless Chrome on the GPU; `?shift=<ms>` puts the page's clock anywhere on the
  channel): `--mode sync` (two Chrome processes 20 s apart, both joining mid-match: the same match, the game time
  equal to 0.02 game-s, both frozen on one step with an equal checksum of every object's place and shield, the
  referee's line equal on both and to the table's), `--mode run` (a window through a match, its result, the
  intermission and the next start: the pick by a tap, the result card, the tally, the layout, the sound kept across
  frames, the console, the requests), `--mode match` (the featured link), `--mode join` (what a page opened mid-match
  chooses), `--mode soak` (round 22: memory over many matches, below). A real phone: `capture/phonelab.mjs --mode live`.
- **Hours of watching** (round 22). Every match is a new frame with a new engine; `livetest.mjs --mode soak` watches
  N matches in a row and reads the browser's memory at every match's start and end, after a forced collection (the
  renderer's, the GPU process's and the whole browser's Pss, the JS heap, DevTools' counts of documents, frames, nodes
  and listeners). `--rate 4` runs the page's clock four times faster (only `Date.now()` is replaced, in the page and
  in every stage: each match still loads its own engine and plays its game to the referee's line, fast-forwarding).
  Measured in headless Chrome on the build host (RTX 3090): 22 matches on the real clock (52 min, a desktop window)
  and 22 on a 4x clock (13 min, an upright phone window). In both every match ended in its own frame with the
  table's line, and at every match's start there were exactly two documents: the page and one stage. The renderer
  held 229 to 311 MB at a match's start with no upward trend (the highest is the first match's; a straight line
  through the starts after the third: -1.5 and -0.95 MB a match), the GPU process 134 to 160 MB (187 to 220 on the
  phone-sized run), the whole browser 551 to 700 MB, the JS heap 3 MB, 57 listeners from first to last. No leak was
  found, so nothing was changed and the page does not reload itself. Not measured: a phone's own browser.
- **Known limits.** The channel is a 25 h loop of 564 matches (457 different games); a longer or fresher one is only
  more instrument time (`play` with more seeds, `table`). Of the 44 games only 18 can go either way, so the long map
  is mostly Blitz against somebody, and the evolved teams appear in 51 matches. The table evens out what the teams
  do not: the games on it go 21 : 79 to 48 : 52 as played (Vanguard against Blitz the most lopsided: Blitz won 10 of 47)
  and 40 : 60 to 50 : 50 as shown, so a weaker side's wins are shown more often than they happen.
  Results are in the page (as hashes of the referee's lines, winners in clear): harmless with nothing at stake. A device clock that is wrong by a minute shows the channel a minute off (the page asks
  no server for the time). A phone too slow to simulate at twice real time would fall behind for good; the Moto is
  not near that.

## Auto: a ready-made program plays the level (2026-12-24; in the release since int17; 74 levels since int18, 80 since int19)

On a level that has one, the game page shows an **Auto** button (the bar on a desktop, beside the pad and sound
buttons under a finger). A press hands each of the player's units a CBOT program that plays the level; the button
then reads **Stop Auto**, and a second press stops the units and takes the programs away again: the controls are
the player's. A third press starts Auto again from wherever things stand.

**Show code** (int17, beside the Auto button; **Code** under a finger) opens a panel over the game with every program
Auto has for the level: the file's head comment, then one heading per unit and its program as written, comments kept.
It is the page's own (no engine part) and the only way to read the astronaut's program, who has no program list in the
game. Esc, Close or a press beside the panel closes it; the game plays on behind it and gets no key meanwhile.
Scenario `capture/scenarios/autocode.mjs`. A robot's program can also be read in the game: Auto's program is the
selected one in the robot's program list while Auto drives it, so the edit button shows what runs (`autoedit.mjs`).

**The console's `list`** (or `help`; int17): every cheat code with a line on what it does, in groups, in a scrollable
list over the game or the menus. One table, `AC_CHEATS` in `level/robotmain.cpp`, is its source;
`capture/cheatlist-check.py` fails when `ExecuteCmd` takes a code the table lacks. Scenario `cheatlist.mjs`.

- **The programs** are `auto/levels/<level>.txt` (`missions101`, the name `?scene=` and `--runscene` take): comment
  lines, then one block per unit, `@unit <ObjectType> <n>` (the n-th unit of that type the player can select, in the
  order they were made) followed by that unit's CBOT program. A unit that does not exist yet (a robot the factory
  will make) gets its program when it appears. They use only what the level gives the player: its units, the
  buildings and research it enables, the instructions its exercises allow (the engine compiles them as it does the
  player's own, token rules included). No stock level file is changed.
- **The astronaut.** Missions 1.1 to 1.3 cannot be won by robots alone: the level gives none (1.1), only the
  astronaut may build (1.2), and take-off needs the astronaut on the deck (1.3). So `Me` gets a program too. It does
  what the player does with the keys and the buildings' buttons: walk, build, order research, a robot, the take-off.
  The stock game has no editor for the astronaut; the engine runs CBOT on it all the same.
- **The rule: could a player in this level do it, by keys or by a program they may write?** Auto does nothing
  else. A winged robot flying by `goto()` passes (exercise 5.4 and challenge 3.2 teach just that: a player's
  program flies there without the winged research); the astronaut flying in mission 1.1 does not (no jetpack yet,
  and the astronaut has keys alone, whose up key is dead until the winged research: `COldObject::EventProcess`).
  The engine holds Auto's programs to it where CBOT would not (`CRobotMain::AcAutoMayFly`, 2026-12-24): on the
  astronaut `jet()` is held down (log `ACAUTO refused=fly`) and `goto()` walks until the winged research is done;
  an astronaut Auto drives that is off the ground 2 s without it logs `ACAUTO foul=airborne`. The runner calls a
  level with either line `FOUL`. Stock already holds every program to the rest: jetpack heat and time (physics),
  `build()`, `research()`, `factory()` (what the level enables), and Auto binds only units the player can select.
  Players' and teams' own programs are untouched (battle trace equal).
- **Code battles.** A battle waits, paused, for its Start button; the player loads programs, presses it and can
  then only watch. Auto does the same: it binds its programs while the battle waits and posts the Start click once
  (`ACAUTO battle start`). After that Stop Auto does nothing and the button reads **Auto plays**
  (`acweb_auto_state()` bit 4). Auto hands programs only to the team of the unit selected when it starts (a battle's
  blue team), and when a unit is destroyed its program passes to the next unit of that type that has none.
- **Engine** (`CRobotMain::AcAutoStart` / `AcAutoStop` / `AcAutoFrame`, `level/robotmain.cpp`; web exports
  `acweb_auto(spec)`, `acweb_auto_state()`, `acweb_level()`): a program is added to the unit's list as read-only
  with the name `auto` and run; the player's own program on that unit is stopped, not changed. Units get their
  programs only once a level's opening film has let go of the controls (the game clock stands during the film,
  programs would not), and Auto closes a SatCom the level opens at its start.
- **Saves and the profile are left alone.** Auto's programs are never written to the profile's program files
  (`SaveAllUserPrograms` skips a program with a file name) nor into a saved game (`Program::acAuto`). A game Auto
  drove in is marked in a save made from it (`Mission ... auto=1`), so loading it and finishing by hand is still
  not the player's own win.
- **A win by Auto is not the player's.** If Auto drove at any time in that game of the level, the win is not
  recorded as passed (no tick in the list, no attempt counted). The page keeps the level as *watched*
  (`localStorage` `acweb.autoWatched`, handed to the engine at start-up as `COLOBOT_AUTO_WATCHED`), and a watched
  mission opens the next one as a passed one does (`CScreenLevelList`; a chapter opens when each of its missions is
  passed or watched). Clearing the site's storage forgets the watched levels; the saves hold nothing of them.
- **Size.** The programs travel as one file, `play/auto/auto.<hash>.json` (the five: 5 KB raw), fetched at the first
  press; the game pack and so the first download are unchanged (`PLAY_KEEP_PACK=1 build.sh play` rebuilds the page
  on the pack in `$BUILD_DIR/pack-play`). `site.json` lists the levels (`auto.levels`): the button shows only there.
  `?autobtn=0`: no button. The duel, battle and live pages have none of it.
- **The headless runner** (`auto/solve.mjs`, the Node build): `node auto/solve.mjs --engine
  $BUILD_DIR/engine/colobot-node.js --data $BUILD_DIR/stage-play/data [--runs N] [--seed n] <level>... | --all`
  starts the level with `COLOBOT_AUTO=<the level's file>` on the fixed step with a seed and prints `WON t=<game-s>`
  (or `TIMEOUT` after the file's `# limit=<game-s>`, `LOST`, `ERROR` with the compiler's message); the engine logs
  `ACAUTO start|bind|error|result`. Same result on every run. `COLOBOT_UNITTRACE=1` adds the units' tracks.
- **Tests:** `capture/scenarios/auto.mjs` (`playdrive.mjs --scene <level>`, desktop or `--mobile`; `AUTO_MODE=win`
  waits for the win and compares every file under `/save` before and after, `stop` presses twice and checks the
  hand-back, `none` a level without a program) and `automenu.mjs` (through the game's menus: the profile after an
  Auto win, the next mission, a reload).
- `auto/survey.py <data/levels>`: what each of the 102 stock levels gives the player (for planning the rest).
- **Round 34 (2026-12-24): 36 of the 38 exercises and 11 of the 13 challenges have a program** (with the pilot's
  two). A level gets one only when the runner wins three runs with the same time **and** every one of 12 seeds
  (`solve.mjs --seeds 12 <level>` prints won / tried): a level whose bots move at random can win three identical
  runs on one seed and lose on the next. Programs that do not pass are kept in `auto/parked/` with the reason
  (exercises 4.3 and 4.5, challenges 2.1 and 2.2); the page offers no button for them.
- **Round 42 (2026-12-25): the ring flyers of missions 2.2, 2.3 and 3.4 no longer swing past their height.** Their
  `Steer()` gave the jet twice the height error: full jet (15 m/s) until 2 m from a ring's height, and then back.
  `Height(z, up, down)` gives it in proportion, 8 m/s up and 4 m/s down at most. Up and down legs of 1 m or more per
  run: 35 -> 11 (2.2 and 2.3), 25 -> 13 (3.4); each wins 12 of 12 seeds, three equal runs (104.81 s for 119.35 s;
  103.10 s for 109.11 s), and one run in Chrome and one at CPU throttle 1.3. Left as they were: mission 3.3 (its
  shooter hops because the reactor makes it land every 6-9 s; with the capped jet it won later or ran out of time and
  hopped as often) and 4.3 (the grabber flies with the engine's `goto()`; the other flyer is the level's own).
- **Round 45 (2026-12-25): Auto never waits for ever in silence.** Three things, none of them in the engine:
  - *A program that knows it cannot go on says so*: `message("Auto gives up: <why>")`. The page reads the engine's
    log (`autoSaid`, on `printErr`), stops Auto and shows "Auto has given up: <why>" with **Try again** (the level
    from the start, Auto pressed). Test: `capture/scenarios/autogiveup.mjs`.
  - *The watchdog*, for programs that do not know: while Auto drives, the page reads the object list once a second
    (read only; the same trace with and without it) and when none of the player's units has moved 0.2 m for
    `acweb.autoPlay.quietAfter` = 300 game-seconds it shows "Nothing has moved for 5 minutes. Auto is probably
    stuck." with **Try again**. It only offers: Auto drives on, and the line goes as soon as a unit moves, Auto is
    stopped or the level ends. 300 s is 5.5 times the longest quiet stretch of a winning run (54 s, mission 4.1; all
    74 levels measured once, `quiet.py` over the runner's unit trace). The list has places, not headings: a unit
    that only turns counts as still, and units that move without getting anywhere are not seen at all.
    Test: `capture/scenarios/autoquiet.mjs` (`AUTO_QUIET=stuck` with a program that stops, `never` on a slow level).
  - *Mission 3.3 builds another shooter.* Why the one shooter died: it flew into a gravity plant's zone, it cooled
    only on ground a metre high while most of the plain lies half a metre under water (reactor out over water), and
    it went home by `goto()` with a hot reactor. The new shooter steers itself (round the plants and the ship),
    lands to cool on dry level ground away from the ants, shoots the ants at a plant from 42 m or more and
    recharges in time; when it is lost the grabber takes the factory another cube and the new shooter a cell, and
    when its cell runs dry out on the plain the grabber changes it. 12 of 12 seeds (before: seed 9 timed out), one
    of them with the second shooter; with every shooter killed by a test it builds five in all and then gives up ("no power cell is left").
    About one run in twelve still loses a shooter, mostly at the northern gravity plant, where the nearest
    landing place is 80 m off.
- **Mission 7.2** (round 45): the legged orga shooter walks to the pads, one burst per target.
- **Mission 7.5** (round 45) and the head line `# select=<ObjectType>`: the level starts with the thumper selected, and
  its sleeping orga shooter wakes only for the unit the camera is on, which the player changes with one key. A program's
  head may now say `# select=Me`: at Auto's first step (the first the player could act in) the engine selects the first
  such unit the player has, through `CRobotMain::SelectObject` as the player's own choice goes; what the player could
  not select is left alone with a log line ("ACAUTO select ... nothing selected"). Once, at the start; no switching
  later. "Show code" says it in words at the top. Levels without the line are untouched: missions 1.1 and 4.1 play
  step for step as before (5,939 and 168,174 steps, same sums). In 7.5 the thumper thumps from the deck, the astronaut
  changes its cell if the ants' first shots left a full one, walks to the orga shooter (slowly at the end: beside it the
  ground falls into a hollow nobody walks out of) and back, and the shooter shoots the seven ants while they lie.
  12 of 12 seeds, 89 to 143 game-s.
- **Mission 8.2** (round 45): lightning takes a robot in the open within a minute, and nothing but the ship and a
  power captor keeps it off (50 m round each). The astronaut, whom lightning does not go for, builds a chain of six
  captors from the ship to the black box; a winged grabber carries the titanium cube for each from the deck, always
  under the chain that stands, fills its cell beside a captor that is struck, then fetches the box (the astronaut
  cannot fly with it and the ridge is too steep to walk). The second grabber goes only if the first is lost.
  12 of 12 seeds, 431 to 639 game-s, no robot lost.
- **Mission 7.4** (round 45): a whole base. The winged grabber brings the cube and four pieces of ore; the astronaut
  builds converter, research center (thumper) and factory, gives the grabber a fresh cell on the way, and has two
  thumpers built, a cell from the deck in each. The first drives to 52 m from the black box and thumps; the grabber,
  waiting on level ground (a winged robot slides down a slope when it stands), sees the thumper's cell fall, flies
  in and takes the box from among the ants on their backs; the second thumper comes aboard, as the mission wants one
  at the ship. 12 of 12 seeds, 624 to 691 game-s, no robot lost.
- **Mission 7.1** (round 45): nothing to build with at the ship. Auto selects the winged grabber (`# select=`): the
  recycler at the old base sleeps until the unit the player looks at comes near. The grabber flies there by the
  northern valley (no flying above 25 m on this planet, and the ridges are higher), takes the nuclear cell that
  lies there for its own, and gives the recycler a fresh cell for its third cube; the recycler makes three cubes of
  the wrecks and drives out of sight of the two ants north of it. The grabber brings the cubes, then a ball of
  organic matter from the nest over the south-east pass (the nest's ants go for robots that shoot or drive, not for
  a winged grabber). The astronaut builds auto-lab and factory, has the orga shooter's plans made and a legged orga
  shooter built, gives it a deck cell; it walks aboard. 12 of 12 seeds, 650 to 667 game-s, no robot lost.
- **Mission 8.1** (round 45): nine ants walk a ring 180 to 290 m round a point north-east of the ship, and
  lightning destroys a robot outright that is more than 50 m from the ship or a power captor (over the 12
  seeds one shooter was lost per 208 s in the open, lightning and ant fire together; the astronaut is not
  struck). Two shooters with the grabbers' cells and no reserve
  did not win. Auto plays the level's own walkthrough: the astronaut carries the three deck cubes to the blue
  flag on foot (he cannot fly with a load, and the straight line is too steep: a way round by the west, found on
  a ground map) and builds power captor, derrick and converter; then cubes of the derrick's ore: the factory, and
  winged orga shooters, two at a time, replaced when lost. The winged grabbers fly to the base and give their
  full cells; the wreck's old cell and empty deck cells lie between the captor's feet, where a strike fills
  them. A shooter flies back in between the feet at cell 0.4 (full again within a minute) and round the base,
  not through it. When no ant is left the astronaut flies home and takes off. The radar the text asks for is
  not in the win rule and is not built. 12 of 12 seeds, 1028 to 2153 game-s, 0 to 5 shooters lost and replaced
  per game. 80 levels.
- **A sleeping unit takes no program** (round 45, engine): a unit the level keeps asleep until the player comes near
  (`proxyActivate`) is not the player's yet, so Auto binds its `@unit` program only once it is awake; it keeps its
  number among the units of its type. Before, the program ran on the sleeping unit (it could move and shoot from
  the first step). `auto/tests/sleeping.mjs --engine <colobot-node.js> --data <data dir>` plays mission 7.5 twice
  with a one-line program on the sleeping shooter: with the astronaut walking there it binds late and speaks, with
  nobody going it never binds. Replayed on 12 seeds each: 4.4, 5.1, 6.3, 7.1, 7.5, 8.2 (all levels with a sleeping
  robot of Auto's), all won; the duel's battle traces are unchanged.
- **A program keeps to what the level teaches and allows**: the instructions of that exercise's help text (a loop
  where it teaches the loop, `motor()` where it teaches steering), only units the player can select, and an
  astronaut who walks (no jetpack in the exercises: `turn`, `move`, `grab`, `drop`).

## The trailer (int21, 2026-12-28)

A 29-s trailer on the battle, duel and live pages (`actrailer.js`; not on the play page).

- **What a visitor gets:** a button "Trailer" in the bar. On a first visit to the battle page also a small card in
  the picture's bottom right corner ("Watch the trailer, 29 seconds", a cross): it goes by itself after 15 s and
  never comes back once it was closed or the trailer was opened, nor after three visits that let it pass
  (localStorage `acweb.trailer`). A click opens the trailer over the page, with sound and the browser's controls;
  the cross, Escape or a click beside the video closes it. At the end: "Watch a duel" and "Close" (on the duel page,
  where the duel is the page behind it: "Back to the duel" and "Watch again").
- **The game waits.** `acweb.hold(true)` stops the engine's frames (Emscripten's `pauseMainLoop`) and suspends the
  mixer: what a hidden tab does to the page. The engine is told nothing, so no step is taken or counted meanwhile,
  and the same seed plays the same game with or without the trailer, equal in every line of `?dettrace=1`
  (`trailertest.mjs --mode same`). `acweb_freeze` (the live channel's wait before a match) was tried first: the game
  stayed the same in every state field, but the frames drawn meanwhile went on counting steps and using the effects'
  random numbers (`n=`, `vrand=` of the trace), and a phone drew the whole scene behind a video. On the live page
  the stage waits too and then catches up with the clock, as a page opened mid-match does.
- **Nothing of the video is fetched before a click.** The script is written into the page by the build (no request
  of its own); the card's picture (13 kB) comes with the card, the poster and one video with the click: 720p on a
  phone, on a connection that asks for less (`saveData`, 2g/3g) and on a screen under 1600 px, else 1080p.
- **The files** (`build.sh trailer`, from `TRAILER_SRC`, the cut; it is outside git, as every video): H.264 high,
  yuv420p, levels 4.0 and 3.1, AAC, `faststart`, two passes: 1080p 9.4 MB, 720p 4.6 MB; a poster (1280 px, 106 kB)
  and the card's picture. Into `$BUILD_DIR/trailer-web`; `site` and `duel` ship them if they are there (without
  them the pages have no button), `live` takes the duel's. The deploy sends them as they are (`video/mp4`,
  `image/jpeg`, immutable, no brotli: a player asks for byte ranges).
- `?trailer=0`: no button, no card; `=1`: the card also for a test driver (which gets none otherwise: its profile
  is always a first visit, and the card would be in every picture of the capture tools); `=720`, `=1080`: that file.
- `capture/trailertest.mjs`: the checks (card, button, the three ways to close, keyboard, the end, reduced motion,
  what is fetched when, the game's wait; `--mode same`: a game left alone against one with the trailer opened in
  its firefights). `serve.py` answers byte ranges.

## Deploy (thiago.pub/autocolobot)

thiago.pub is CloudFront (distribution `EJLT6FMDLT5`) in front of the S3 static-website bucket
`thiago.pub` (us-west-1), whose index document is `public-resume.html`.

```bash
autocolobot/web/deploy-thiago-pub.sh --site $BUILD_DIR/site --play $BUILD_DIR/play          # dry run
autocolobot/web/serve.py $BUILD_DIR/upload --https cert.pem key.pem --port 8765  # check it locally
autocolobot/web/deploy-thiago-pub.sh --site $BUILD_DIR/site --play $BUILD_DIR/play --apply  # publish
autocolobot/web/deploy-thiago-pub.sh --duel $BUILD_DIR/duel --check-remote             # the duel alone: dry run
```

- **Dry run by default:** it stages the exact bytes to upload in `$BUILD_DIR/upload/<key>` and prints
  every object with its headers, the `aws s3 cp` commands and the invalidation; no AWS call without
  `--apply` (or the read-only `--check-remote`).
- Hashed files: brotli (quality 11), `Content-Encoding: br`, `Cache-Control: public, max-age=31536000,
  immutable`; CloudFront compresses only some types and only objects of 1-10 MB, so the data pack must be
  pre-compressed. `.wasm` is `application/wasm`.
- The page goes up twice: as `autocolobot/public-resume.html` (the bucket's index document, so
  `/autocolobot/` works with no CloudFront change; S3 redirects `/autocolobot` to `/autocolobot/`) and as
  `autocolobot/index.html`, `Cache-Control: no-cache`, uncompressed (CloudFront compresses HTML). Pages
  are uploaded last; old hashed files stay. The invalidation names only the pages and the redirects.
- **A page-only change** (same engine and pack, so the hashed files are already published): give only the
  site that changed (`--site` and `--play` are each optional) and `--pages-only`. Only that site's two
  page keys are uploaded and invalidated; before uploading, `--apply` checks with a read-only listing that
  every hashed file the page names is in the bucket with the staged size (`--check-remote` shows the same
  check in a dry run).
- `serve.py` serves a staged upload like the bucket would: each object's headers from
  `_headers.json`, the index document, the `/dir` → `/dir/` redirect, 404s. Use `--https` (a self-signed
  certificate): browsers only offer brotli over HTTPS.
- `--site`, `--play`, `--duel` and `--live` are each optional (at least one). `--duel` goes to `<prefix>/duel/` (page as
  `index.html` and `public-resume.html`, like the others) and is invalidated with the one wildcard path
  `/<prefix>/duel*`; only the given sites are uploaded and invalidated.
- `--live $BUILD_DIR/live` goes to `<prefix>/live/` (invalidated as `/<prefix>/live*`): the page like the others,
  its stage (`stage.html`, the duel page the matches play in) as a page under its own name and before the page that
  names it, the share image as it is (`image/jpeg`, immutable, no brotli); `stage.json` is build metadata and stays
  behind. The live site carries its own copy of the duel's engine and pack (same hashes, another address). Build it
  with `LIVE_BASE_URL=https://thiago.pub/autocolobot/live` so link previews get the image's full address.

## What differs from the native build

| Area | Web build | Where |
|---|---|---|
| Libraries | Emscripten ports: SDL2, SDL2_image (png), SDL2_ttf, libpng, zlib, Boost 1.83 headers | `cmake/emscripten.cmake` |
| PhysFS | 3.2.0 built from source (FetchContent), directories only (no archivers, so no zip mods) | `cmake/emscripten.cmake` |
| Boost.Filesystem | `std::filesystem` (the web build is C++17); native keeps Boost | `src/common/filesystem.h` |
| Sound | the page's Web Audio mixer behind a web backend of the sound interface (see Sound); `OPENAL_SOUND=OFF`, libsndfile stubbed (the engine opens no sound file) | `sound/websound`, `web/acsound.js`, `lib/webstubs/sndfile.h` |
| Translations | none: no `po/`, gettext is musl's built-in (returns the English text) | |
| Desktop files, data install | not built | `CMakeLists.txt` |
| CBot | static library | |
| Exceptions | native wasm exceptions (`-fwasm-exceptions`) | |
| Graphics | GL 3.3 device only, on a WebGL 2 (OpenGL ES 3.0) context; gl14/gl21 and EXT framebuffers not built; the GL version is reported as 3.3; GLEW is Emscripten's emulation; wireframe/debug-line calls are no-ops; textures uploaded as RGBA; buffers never mapped | `glutil.cpp`, `gl33device.cpp`, `glframebuffer.*` |
| Shadow map | `DEPTH_COMPONENT24` (WebGL 2 has no 32-bit normalized depth), `CLAMP_TO_EDGE` instead of `CLAMP_TO_BORDER` + border colour, the white border emulated in `fs_normal.glsl` (`#ifdef GL_ES`); only the offscreen (framebuffer) path | `glframebuffer.cpp`, `gl33device.cpp`, `engine.cpp`, `fs_normal.glsl` |
| Anisotropy | `EXT_texture_filter_anisotropic` enabled with `emscripten_webgl_enable_extension`, used only if the browser has it | `gl33device.cpp` |
| Multi-draw | `glMultiDrawArrays` (text, debug lines) only with `WEBGL_multi_draw` (Chromium); without it (Firefox, Safari) one `glDrawArrays` per primitive | `gl33device.cpp` |
| Terrain | each texture square's rows joined into one triangle strip (degenerate triangles): same triangles, brick/step (4 here) times fewer terrain draw calls; median draws per frame 8.1k → 2.9k | `terrain.cpp` |
| Window | not SDL-resizable; the page sets the size (`acweb_resize`); no swap interval (on Emscripten 0 would mean an uncapped `setTimeout` loop) | `app.cpp` |
| Shaders | GLSL 330 → GLSL ES 3.00 at pack time | `gl33_to_es3.py` |
| Main loop | `CApplication::Frame()` called by `emscripten_set_main_loop_arg` (requestAnimationFrame in a browser, setImmediate when headless); the native loop calls the same `Frame()` | `app.cpp` |
| Threads | none: `CResourceOwningThread::Start()` runs the function inline | `resource_owning_thread.h` |
| Crash handlers | no signal handlers | `main.cpp` |
| Timing | `emscripten_get_now()` (sub-ms) instead of `SDL_GetTicks()`; one frame advances at most 0.1 s of real time (a hidden tab pauses the game instead of jumping) | `system_other.cpp`, `app.cpp` |
| Simulation steps | the page turns on substeps (auto: ~10 at 60 fps on a desktop, 0.0067 game-s each against native's 0.0052) and CBOT instructions scaled to game time (env switches above; native defaults unchanged) | `app.cpp`, `script.cpp`, `index.html` |
| Debug menu | its per-frame terrain pick under the mouse (`CDebugMenu::HandleFrameUpdate`, ~40% of a simulation step) runs only while the menu is open; native keeps the stock order so its frame rate stays the baseline's | `debug_menu.cpp` |
| System dialogs | logged, answered OK (no stdin prompt) | `system_other.cpp` |
| Logs | console (stderr); `ACWEB fps= step=` every 2.5 real s | `app.cpp` |
| Outcome | `Module.onGameResult(result, gameSeconds)` at YOU WIN / YOU LOSE | `robotmain.cpp` |

Some gl33 fixes apply natively too (the native runs use the gl14 device, so they don't see them).
They bring gl33's look to gl14's, the reference:
- Directional light directions are normalized, as fixed-function lighting does. Unnormalized, the
  Volcano scene's negative terrain light (`dir=1;0;-1 color=-0.70`) blacked out whole slopes (the
  "dark band" of phase a).
- The global (scene) ambient (`SetGlobalAmbient`, a stub in gl33) is applied.
- Particles fade out (upstream #741): the texture-factor operations the engine fades particles with
  are passed to `fs_normal.glsl`.
- The specular `pow()` no longer takes a negative base (undefined behaviour).

## Data

The pack holds only what the Volcano battle loads (`data-manifest.txt`, found by tracing the
files a full headless game opens, plus what the renderer loads in a browser). The autocolobot
save (`savegame/thiago/saveTropica3/`, with the variant's `data.sav`) is in the data dir; the save
dir `/save` starts empty and writable, and is searched first, so a page can drop a different
`data.sav` there before the engine starts.

## Licenses

The engine and data are GPLv3 (`autocolobot/colobot/LICENSE.txt`, `data/LICENSE.txt`). Serving
the `.wasm` conveys object code: the page must link to the corresponding source (phase d).
Libraries inside the wasm: SDL2, SDL_image, SDL_ttf (zlib), FreeType (FTL), HarfBuzz (MIT),
libpng, zlib, Boost (BSL-1.0), PhysFS (zlib), Emscripten runtime (MIT/UIUC).

The trailer (int21): made with AI video (Google's Gemini Omni) from pictures of this game, cut with ffmpeg. Its
music is the project's own `duel` loop (`sound/synth.py`). Its title is set in Lato Black, © 2010-2011 Łukasz
Dziedzic, SIL Open Font License 1.1 (the font is only drawn into the picture, not shipped). The page says under
the video: "Made with AI video from scenes of the game."
