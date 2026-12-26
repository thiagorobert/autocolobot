# Capture harness (reference screenshots + fps of a web build)

`capture.mjs` plays a seeded game of a built page (duel by default) in **headless Chrome on the GPU**, freezes the
simulation at fixed game times, pins the camera for each reference view, saves one PNG per view and measures the
frame rate. No npm dependencies: Node ≥ 22 (the emsdk's node works) and a Chrome binary (puppeteer's cache
`~/.cache/puppeteer/chrome/*` by default, or `--chrome` / `CHROME=`).

```bash
NODE=$EMSDK/node/*/bin/node
$NODE autocolobot/web/capture/capture.mjs --site $BUILD_DIR/duel --out /path/outside/git/shots/001-baseline
python3 autocolobot/web/capture/compare.py <before dir> <after dir> <out dir> [--scale 0.5] [--stack]
```

- **Out:** `<shot>.png` (1920x1080), `capture.json` (GPU renderer string, fps, wire size, the camera of every
  shot, the game's result), `console.log` (the engine log; `DUELCAM` lines = the director's cuts).
- **Views:** `shots-duel.json` (seed 1001, quick-A1): base overview, river vista, robot close-up, the director's
  own view on the march and in the firefight, a pinned firefight view, an explosion, the flyer fight. A shot's
  camera is absolute (`eye`/`look`, metres), relative to a unit (`target` by team and object type, `azRel` =
  degrees from "behind it, facing its nearest enemy", `dist`, `pitch`, `lift`, `toEnemy`), or `director: true`
  (the page's own camera). Same seed + the fixed step = the same game state at every freeze, on any machine;
  particles are visual-only and may differ a little between runs.
- **The featured game:** `--no-seed --shots shots-featured.json` (the address names no game, so the page plays its
  featured one, quick-RW seed 2103): eight director views from 40 to 362 game-s.
- **The long map:** `--shots shots-duel-long.json` (seed 1001, `variant=long-quick-A1`): the whole map from the
  south-west and from above, a base, the middle way, the west valley, the east ridge's saddle, and the director's
  view on the march and in the first fight.
- **fps:** `--fps A:B` (default `60:100` game-s: the march and the first firefight) at 1920x1080 with the frame
  rate uncapped: median and 5th percentile (`p5Fps`, from the 95th-percentile frame time), frames frozen for a
  shot left out. `cpuMedianMs` = time inside the frame callback (simulation steps + draw calls). The game runs
  at the page's speed inside the window and at `--seek` (8) outside it. Other load on the host moves these
  numbers by 10-20 %: compare runs taken close together, and rerun a surprising one.
- **GPU:** check the `renderer` line (`ANGLE (NVIDIA ...)`); `--angle gl-egl` (default) is the honest fast path.
  `--angle vulkan` also renders on the GPU but headless Chrome spends ~25 ms presenting each 1080p frame.
  `--angle swiftshader` = no GPU (the page picks its low preset).
- **Sandbox:** Chrome runs with `--no-sandbox` (Ubuntu's AppArmor blocks the user-namespace sandbox; the page is
  this build's own, served from 127.0.0.1). `CHROME_SANDBOX=1` keeps the sandbox on.
- **Weak machines:** `--angle swiftshader` is the floor (no GPU): read `meanFps` there (frames per second of wall
  time), not the median: most frames return at once and every few block. `--fill` drops the fixed resolution, so the
  page sizes the canvas as for a visitor and its automatic quality acts (`end.autoQuality` in `capture.json`);
  `--cpu-throttle N` slows the page's thread N times (the level then takes minutes to load); `--gl-stats` counts the
  WebGL calls per frame (draws by vertex count, uniforms, buffer uploads); `--pin ex,ey,ez,lx,ly,lz` holds one
  camera for the run; `--no-shots`; `--dump-frames file.json`.
- **Phones:** `--mobile 412x915@2.625` = a Pixel 8's window (CSS size @ devicePixelRatio; `915x412@2.625` = held
  sideways), with touch and a phone's user agent, so the page picks its phone preset; implies `--fill`.
  `--page-shot name.png` = the whole page at the end. `--bench` runs the page's own benchmark (`?bench=1`: every rung
  of its quality ladder and every costly setting on one frozen moment) and writes `bench.json`. With `--gl-stats`,
  `capture.json` also lists the rare, costly WebGL calls after the load by game time (`glStats.events`: shader
  compiles, texture and buffer creation): first-use work that shows as a hitch.
- `phonetest.mjs`: the page in a phone-sized window of Firefox or WebKit through playwright-core (`--playwright <dir
  with node_modules>`, `--browsers <PLAYWRIGHT_BROWSERS_PATH>`): does it start, which preset and rung, the frame
  rate, page errors.
- `--discover files.txt`: lists the files the engine opened under `/data` (build with `STAGE_ALL=1` first) to
  make a data manifest (and `files.txt.times.json`: every open with its time, to see what a level load spends its time on). `--to-end`: play to the end and record the result.

Engine hooks it uses (web exports, render only; `level/robotmain.cpp`): `_acweb_freeze_at(t)` (freeze at that game
time, then `Module.onShotFreeze(t)`), `_acweb_freeze(0|1)`, `_acweb_camera(pin, ex, ey, ez, lx, ly, lz)` (metres),
`_acweb_objects()` (sets `Module.acwebObjects`), `_acweb_gametime()`, `_acweb_speed(f)`.

## Phone window and camera sweeps (`phonecam.mjs`)

```bash
$NODE autocolobot/web/capture/phonecam.mjs --site $BUILD_DIR/duel --out <dir>                         # Pixel 8a upright
$NODE autocolobot/web/capture/phonecam.mjs --site $BUILD_DIR/duel --out <dir> --mobile 915x412@2.625   # sideways
$NODE autocolobot/web/capture/phonecam.mjs --site $BUILD_DIR/duel --out <dir> --desktop 1600x900 --query quality=high --sweep poses.json
```

The duel page in a phone-sized Chrome window (touch, a phone's user agent; `?stats=1` unless `--query`). Checks: the
phone preset and start rung; every overlay inside the window and none over another (bar, stats box, hint, the
camera's chip and controls panel, the result card), at the start, with the free camera, following, at the result;
the touch camera (double-tap, one finger, two fingers dragged, pinch, a tap on a unit); the ladder going down when
the page's thread is slowed 20x (DevTools), with the resolution kept, and back up after; the duel to its result with
the camera in use. 27 checks; exit 1 if one fails. The ladder's rule for a slow page with made-up readings, on any of
the three pages: `capture.mjs --site <site> --out <dir> --no-shots --query auto=1 --eval capture/ladder-rule.js` (prints `ok` and
the checks). With `--query "auto=1&quality=phone"` it also checks what a phone stores about a rung that proved too heavy. `--no-ladder`, `--no-end` skip those parts.
`--sweep poses.json` instead flies the free (or follow) camera through a list of poses with the game frozen at each
pose's time and saves one picture per pose (to look for holes, seams and pops where the director never goes);
the pose goes through `accam.js`, so the camera's limits apply. `sweep.json` has where the camera really was and a
33 x 33 grid of ground heights (to place poses). `--desktop WxH`: a desktop window instead of the phone.

`capture.mjs --pin ex,ey,ez,lx,ly,lz --view 1300 --gl-stats` times one free-camera view (`--view`: how far it sees,
metres); `--cpu-throttle N --throttle-late` slows the page's thread only once the level has loaded.

## Free camera test (`camtest.mjs`)

```bash
$NODE autocolobot/web/capture/camtest.mjs --site $BUILD_DIR/duel --out <dir> --state-at 250            # Chrome
$NODE autocolobot/web/capture/camtest.mjs --site $BUILD_DIR/duel --out <dir> --state-at 250 --plain    # no camera, no input
$NODE autocolobot/web/capture/camtest.mjs --browser firefox --playwright <dir> --browsers <dir>/browsers ...
```

Drives the duel page's free camera (`web/accam.js`) with real key, mouse, wheel and touch events and a synthetic
gamepad (a `navigator.getGamepads` shim), with the game slowed to speed 0.25 meanwhile, and checks what the camera did:
the take-over without a jump (frozen, the engine's view before and after), every key's direction, the drag's angles,
the wheel, the ground / ceiling / map-edge limits, F on the first firefight (seed 1001, 98.5 game-s), the controls
panel, following a unit (a click, the orbit, the zoom, N / B, Esc, a unit that is gone, a click with the automatic
camera), the pad's sticks, triggers, dead zone and buttons, a second device with odd resting axes, two raw
(non-standard) pad layouts that have to be learnt, the hand-back glide, touch (Chrome only). Then it plays to the end
at speed 8 with keys, mouse and pad still going (free and follow camera) and checks the result (seed 1001: Blue by KO
at ~280.4 game-s) and the result overlay; then that the battlefield stays (the engine runs, the objects stand still,
the camera flies and follows, one result only) and that "Replay this one" reloads the same seed with the camera's
settings remembered. `--no-storage`: localStorage throws; the same checks, and after the reload the defaults.
Since 12-22 (round 4, new team programs) seed 1001 is another game: the first shooters meet at 95-98 game-s and both
die at 98.1, and Blue wins by KO at 519.71-519.77 game-s (referee `t=514.7`). Run it with
`--start 92 --fight 95.6 --slow 0.08 --expect-winner 1 --expect-seconds 519.74` (`--slow`: the game's speed during the
checks, default 0.25; slower so that the followed unit lives through them).
Since 12-22 (round 5, Hawk opens with a flyer and Blitz answers with one) seed 1001 is another game again: the two
flyers meet at ~122 game-s and both fall by 128, the ground units meet at 218-222, and Blue wins by KO at 254.4 game-s
(referee `t=249.3`). Run it with `--start 118 --fight 122 --slow 0.08 --expect-winner 1 --expect-seconds 254.4
--state-at 200` (the flyers' duel), or `--start 212 --fight 216` without `--state-at` (the ground fight: the game
ends 35 s later, so the play-to-the-end part starts after any useful `--state-at`).
Since round 7 add `--expect-referee 249.3`: the end check then asks for the referee's own time exactly (the same in
every run of a game) and for the page's clock within 0.5 s of `--expect-seconds` (it is read at the frame that shows
the result: 254.43 and 254.463 seen; without `--expect-referee` the old window of 0.06 s applies). Also since round 7
the view is waited for to stand still before the take-over is compared, and the game is frozen for the two clicks
on a unit, which must be one the page's picker gives for its place: 109 checks in Chrome, 103 in Firefox.
Since round 8 (12-22, the builders' shared programs; codebattle/README.md 4r) seed 1001 is the same game up to
the ground fight: the flyers meet at ~122 game-s as before, the ground units meet at 218 and now both fall, and after
a second round Blue wins by KO at 389.7 game-s (referee `t=384.6`). Run it with `--start 118 --fight 122 --slow 0.08
--expect-winner 1 --expect-seconds 389.7 --expect-referee 384.6 --state-at 200` (the flyers' duel) or with
`--start 212 --fight 216` and no `--state-at` (the ground fight; at 219.5 the two units are 0.8 s from falling and Firefox's run followed one of them to its end: a script error, not a failed check). The state at 200 s is a new reference (the
builders drive a few centimetres differently from 67 s on): compare the plain, Chrome and Firefox runs with each other.
`--no-reload` skips the reload; `--query stay=0` checks the old quit at the result. `--state-at T` writes every object's position and
shield at game time T to `state.json`; the `--plain` run (no camera, no input) must give the same file (`cmp`).
Out: numbered PNGs (before/after views), `camtest.json` (each check with its numbers), `console.log`; exit 1 if a
check failed. Chrome needs nothing (DevTools protocol, as `capture.mjs`); Firefox needs `playwright-core` and its
Firefox (`npm install playwright-core`, `PLAYWRIGHT_BROWSERS_PATH=<dir>/browsers node
node_modules/playwright-core/cli.js install firefox`; on this host under `/workspace/autocolobot-gfx-cache/playwright`).
The end time moves by a few steps from run to run (280.37-280.45 seen before the camera existed), and the referee's
`CBRESULT` line shows `live=1 weak=1` or `live=2 weak=0` for the winner on the same seed, also before it.

## The live page: `livetest.mjs`

```
$NODE autocolobot/web/capture/livetest.mjs --site $BUILD_DIR/live --out <dir> --mode sync --at 5:30 --gap 20
$NODE autocolobot/web/capture/livetest.mjs --site $BUILD_DIR/live --out <dir> --mode run --at 3:-8 --mobile 915x412@2.625
$NODE autocolobot/web/capture/livetest.mjs --site $BUILD_DIR/live --out <dir> --mode match --at 6:0
$NODE autocolobot/web/capture/livetest.mjs --site $BUILD_DIR/live --out <dir> --mode join --at 5:40
$NODE autocolobot/web/capture/livetest.mjs --site $BUILD_DIR/live --out <dir> --mode soak --at 1:-8 --matches 22 --rate 4
```

The live page (`web/live/live.html`, README "The live page") in headless Chrome on the GPU. `--at <n>:<s>` opens the
page s seconds after match n's start (negative: in its intermission) through the page's `?shift=`; every window of a
run gets the same shift, so they share a clock as real visitors do. `sync`: two Chrome processes `--gap` s apart, both
joining mid-match: the same match, the same game time (five readings), both frozen on the same step with the same
checksum over every object, the same referee line, equal to the table's. `run`: one window (a desktop's or a
phone's) through a match, the result, the intermission and the next start, with a pick by a tap. `match`: the
featured duel's link (`?match=<n>`). `join`: what a page opened mid-match chooses (join or wait) and how long the
fast-forward takes. `soak`: one window through `--matches` matches in a row, the browser's memory read at every
match's start and end after a forced collection (Pss of the renderer, the GPU process and the whole browser from
`/proc`, the JS heap, DevTools' counts of documents, frames, nodes, listeners); `--rate <k>` makes the page's clock
run k times faster (`Date.now()` replaced in every document; 1 = the real clock), each match still played to its end
in its own frame; fails if a match was not, if an old stage's document is still alive at a start, or if the
renderer's or the GPU process's memory grows by `--leak` MB a match (3). `run` also taps the sound cue and picks the
next match on the result card. Out: pictures, `livetest.json`, `console-<window>.log`; exit 1 if a check failed.
On a real phone: `phonelab.mjs --mode live --url '<lan address of the live page>?shift=<ms>'` (below) reports the
page's choice, the fast-forward's seconds and rate, and the frame times and the lag behind the clock once it is on it.

## Single frames that do not belong: `flicker.mjs`

```
$NODE autocolobot/web/capture/flicker.mjs --site $BUILD_DIR/duel --out <dir> --playwright <dir> --secs 90 --query seed=1001
$NODE autocolobot/web/capture/flicker.mjs --site $BUILD_DIR/duel --out <dir> --playwright <dir> --drive free-far --drive-at 4
$NODE autocolobot/web/capture/flicker.mjs --site $BUILD_DIR/duel --out <dir> --playwright <dir> --drive free-far --drive-at 2 --query 'seed=1001&speed=0.25'
$NODE autocolobot/web/capture/flicker.mjs --site $BUILD_DIR/live --out <dir> --playwright <dir> --query match=270 --browser firefox --browsers <dir>
$NODE autocolobot/web/capture/flicker.mjs --video <screen recording> --out <dir>
```

Does a page show a frame that comes and goes: a white flash, a frame from another camera, a canvas left blank by a
resize? Every frame the engine's canvas holds when the browser takes it is read (a 16x9 grid of brightness, after
the last `requestAnimationFrame` callback of the frame, in every document of the page: the live page's stage is
its own), with the canvas's size, the engine's camera, the free camera's own numbers, the game clock, the rung and
the console lines on one clock. A **flash** is a frame, or up to `--run` (3) frames, unlike the one before by
`--thr` (5 of 255, mean over the grid) or more while the frame after is like the one before again. A cut, a camera
move and an explosion that lasts are not. Each flash is listed with its kind: `camera` (the engine's camera left
its path for that frame; with the free / follow camera: it is not where the page put it), `picture` (the camera
stood still and the brightness changed), and two that are listed but not counted: `shake` (the explosion shake: a
few centimetres, the brightness the same) and `steering` (someone flying the camera turned back). `camera` lines
below the flashes are frames where only the camera numbers show it (a jump too small for the grid). Exit 1 if
flashes + camera lines exceed `--allow` (0).

`--drive free` flies the free camera (Tab, keys held, mouse drags) through the browser's own input; `free-far` with
long mouse paths, `follow` follows units. `--browser firefox` is Playwright's Firefox (as `camtest.mjs`), both
headless on the GPU. `--headed 1 --record 1` opens a window on `$DISPLAY` (a private Xvfb; it refuses `:0`) and
records that display at 60 frames/s: the recording goes through the same detector (`--video` does that for any
recording: the page around the canvas is in it too). `--samples <dir>` runs an earlier run's samples again.

The flash of 2026-12-23 (the stock camera switched on for one simulation step by the referee's `camerafocus()`
every 8 s; `../README.md`, the duel page's free camera) showed only when that step was the last before a frame: about one event in seven
at speed 2, so a 90 s run of the old build could pass. With `speed=0.25` nearly every step is drawn: the old build
then fails every run (game time 3 s + n x 8 s) and the gate is sure. Its second form (the explosion camera when the
selected unit is destroyed) has no fixed times: `--site $BUILD_DIR/live --page stage.html --query
'variant=long-quick-AR&seed=2106&speed=0.25' --secs 370` has one at 88.5 s of game time. Run both kinds: plain runs
for anything else that flashes, the slow ones for this class of bug.

## A real phone: `phonelab.mjs`

`node phonelab.mjs --serial <adb serial> --url 'http://<lan host>:<port>/<build>/?stats=1&seed=1001' --out <dir>
[--seconds 120]` plays the page in Chrome on an Android phone over USB (adb + Chrome's remote debugging) and prints the
frame rate, the frames over 33 / 50 / 100 ms, whether the slow frames were the page's own work, and the quality
ladder's steps; with `bench=1` in the address it waits for the benchmark and writes its table (`bench.txt`,
`phonelab.json`). It opens one tab of its own, never looks at the phone's other tabs, closes its tab at the end, and
reads heat and battery before and after. The LAN must serve the build (the phone cannot reach 127.0.0.1).

## The full game: `gameshot.mjs`

Pictures of the game page (`build.sh play`) per level, started with `?scene=<level>`; options in the file's header.
`--water [N]` (round 7) puts the camera on the level's water, which is lava on Volcano and Crystalium: it reads the
map through `acweb_ground` (the lowest value, where many points share it, is the water's level), takes the points of
open water 12-45 m from land and pins up to N views from the shore (`acweb_camera`). Use `--at 40` or later: a
mission starts with the ship's landing, during which the ground is not drawn. `--cam ex,ey,ez,lx,ly,lz` pins one
view by hand.

```
node gameshot.mjs --site $BUILD_DIR/play --out <dir> --playwright <dir> \
     --scenes missions601,missions602,missions604,missions401,missions403 --water 2 --at 40 [--query 'look=0&post=0']
```

Checked with it on 2026-12-22 (stock renderer against look 2 with HDR, 1080p): the lava of Volcano 6-1, 6-2, 6-4 and
Crystalium 4-1, 4-3 has no black squares and is not blown out (no pixel at 255 in a 600x300 crop of 6-4; mean colour
215/85/15 against stock's 156/83/24: hotter and redder, its cell pattern kept). Mission 6-6 fails by itself within
40 s under both renderers, so it has no picture.

## Playing the game page with fingers (`playdrive.mjs`, `phoneplay.mjs`)

```bash
$NODE autocolobot/web/capture/playdrive.mjs --site $BUILD_DIR/play --out <dir> --script autocolobot/web/capture/scenarios/e1.mjs --mobile 915x412@2.625 --query "scene=exercises101&kbh=200"
$NODE autocolobot/web/capture/phoneplay.mjs --serial <adb serial> --url http://<lan host>:<port>/<build>/?scene=exercises101 --out <dir> --script autocolobot/web/capture/scenarios/mx.mjs
```

A scenario is a module whose default export gets a helper: `tap(x, y)` / `drag` / `pinch` (fractions of the canvas, real
touch events through the debugging protocol), `type` / `ime` / `key` (playdrive: text as a keyboard or as an input
method would send it), `ev(js)`, `shot(name)`, `sleep`, `log`. `playdrive.mjs` runs it in headless Chrome as a phone
(`?kbh=<px>` stands in for a keyboard). `phoneplay.mjs` runs it on a real phone: it opens one tab of its own (found by
a token in its address, never by listing tabs), taps and takes pictures through that tab's own debugging socket, and
uses `adb shell input text|keyevent` and `adb exec-out screencap` (`text`, `keyevent`, `screen`: the real keyboard
shows only there) only while its page is visible and has the focus; it leaves fullscreen, closes its tab and reads
heat and battery before and after.

`playui.mjs` gives a scenario the game's own controls: `const u = ui(h)`, then `await u.tap(/^Missions/)` (a button
by its name or tooltip), `u.find(re, /List/)`, `u.tapC(control, fx, fy)`, `u.dump()` (every visible control: event
number, class, the rectangle it is drawn in as fractions of the canvas, enabled, name; the engine's `acweb_ui_dump`)
and `u.sizes()` (buttons, checks, lists and edits with their size in CSS px: what a finger gets). Positions follow
the interface's scales, so one scenario runs on any window.

The scenarios the gates run are in `capture/scenarios/` (round 9; before, they lived in each round's build directory
and went stale). All find the game's controls by name:

| scenario | runs with | what it does |
|---|---|---|
| `w2.mjs` | `playdrive.mjs --mobile 915x412@2.625` | the menu walk: name, main menu, the short options and through "All options" the stock tabs, missions, a level, pause, save, load; sizes at every screen |
| `op.mjs` | the same, `--query "optlang=all&sound=1"`; also `--res 1280x720` (a mouse) | the short options under a finger: the Options button opens the page's panel; each setting is changed, the page loaded again, the settings read back (the engine's getters, `colobot.ini`); "All options"; the same from the pause menu. With a mouse: the stock screens, no panel. **Asserted**: `result.ok`, `checks` |
| `e1.mjs` | the same, `--query "scene=exercises101&kbh=200"` | an exercise: HUD sizes, a tooltip while a finger rests, the SatCom, the editor, compile, run |
| `t6.mjs` | the same | the editor: 30 lines typed, the picture pans, a drag scrolls, a long press selects, compile, OK |
| `cov.mjs` | the same | `e1` with what the ladder sees at each screen (`acweb.uiCovers`, the rung, its log) |
| `desk.mjs` | `playdrive.mjs --scene exercises101 --res 1280x720` | a desktop with mouse and keyboard: no touch layer; bot, new program, type, compile |
| `mm.mjs` | `phoneplay.mjs` (a real phone), the page's start address | the menu walk from upright, with save and load |
| `mx.mjs`, `mx3.mjs` | `phoneplay.mjs`, `?scene=exercises101` | the exercise from upright with the real keyboard; `mx3` adds the ladder's readings |
| `mo.mjs` | `phoneplay.mjs`, the page's start address or `?scene=exercises101` | the short options on a real phone: the panel, a picture of the phone's screen, each setting changed, read back and put back as found; with a scene, the object's bar too. Asserted (`checks`) |
| `ml.mjs` | `phoneplay.mjs`, `?scene=missions101#secs=150` | the ladder's memory on a real phone: a quiet level left alone, the rung, the bars and the steps every 5 s, the stored bars before and after |

Their results are read, not asserted: each prints its readings as JSON (`result.json`); compare with an earlier run's.

## A broken connection: `netcut.mjs`

Does the page get through a download that is cut (`index.html`: `netFetch`; README "A broken connection")? The
script serves a built site itself and breaks the files on purpose, then loads the page in headless Chrome (GPU) or
Playwright's Firefox, desktop or `--phone 1` (412x915):

    node netcut.mjs --site $BUILD_DIR/duel --page duel --out <dir> --playwright <dir with playwright-core> \
                    [--serve s3|ranges|plain] [--browser chrome|firefox] [--phone 1] [--cases mid,twice,...]

- `--serve s3`: every file gzip-encoded and ranges answered in encoded bytes, as thiago.pub does with brotli (the
  page starts a cut file again and skips what it has); `ranges`: plain files with `Accept-Ranges` and an ETag (the
  page asks for the rest); `plain`: no ranges (`serve.py`).
- Cases (the head of the file): the browser's own abort at 0 %, the connection dropped before the headers, a cut in
  the middle, two cuts in a row, the scripts and a variant's file, offline for 10 s, a stalled body, every try cut
  until "Try again" shows and is pressed, a 404 (no second request), sound and music refused for good, the page's
  own script refused, and for `--page live` the live page's script and stage frame.
- A case passes when the game runs, the overlay said what it should, and the first 400 simulation steps
  (`?dettrace=1`, seed 1001) are those of the uncut run (`base`). `requests` and `sentOverSize` show what was asked
  for again (with `ranges` about 1.0 to 1.1 times the file, with `s3` the cut part more).
- `netchange` and `linkdown` change the network for real and only run inside a network namespace:
  `~/orchestrator/topics/autocolobot-graphics/tools/livecheck/netns node netcut.mjs --h2 1 ...` (rootlesskit +
  slirp4netns, no sudo; the script's server and the browser are both inside). **`--h2 1` is needed for them:**
  Chrome ends the running downloads of an HTTP/2 connection when the network changes (`ERR_NETWORK_CHANGED`, what
  thiago.pub's visitors get), but leaves HTTP/1.1 downloads alone (without `--h2` the two cases pass with no
  interruption at all, also when the files come through the namespace's interface: `--base` with a
  `--server-only` server outside). Firefox does not cut on an interface appearing; with the link down it cuts
  downloads that come through that link.
- Read on 2026-12-25 (duel, Chrome, `--serve s3 --h2 1`, in the namespace): int18's page ends at "Could not load the
  engine / Failed to fetch" 6 s in; this page runs after 25 s with 4 interruptions (the interface appears and goes:
  both files cut twice) and after 33 s with the link down for 10 s; the same 400 steps.
- Out: `netcut.json`, `<case>.png`; one JSON line per case; exit 1 if a case failed.
