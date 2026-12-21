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
