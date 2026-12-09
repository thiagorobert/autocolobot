# autocolobot in the browser (WebAssembly)

The same engine as the native runs (Colobot: Gold Edition 0.1.12 + the autocolobot patches),
compiled with Emscripten to WebAssembly and rendering through WebGL 2. Phase (a): the engine
builds for the web, plays a Volcano battle headless under Node, and boots in a browser to its
main loop. Phase (b): rendering on WebGL 2 without errors (shadows, anisotropy, particle fade),
the canvas sized to the page and devicePixelRatio, web settings, and the outcome on the page.
Phase (c): the simulation steps like a native run's (substeps, CBOT instructions scaled to game
time), so battles end as natively; `?variant=`. The real page (d) comes later.

## Build

Needs an Emscripten SDK (tested with emcc 7.0.3), CMake ≥ 3.14, Python 3 and network access on
the first build (Emscripten ports, PhysFS 3.2.0 source, Boost 1.83 headers).

```bash
EMSDK=/path/to/emsdk BUILD_DIR=/path/outside/git autocolobot/web/build.sh   # engine + data + site
autocolobot/web/build.sh engine|data|site                                   # one step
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
- `site`: `index.html`, the engine, the pack and `variants/` in `$BUILD_DIR/site`, and their sizes (raw, gzip, brotli).

The native build is unchanged: plain `cmake` never reads the Emscripten branch.

## Run

In a browser (any static server; `.wasm` must be served as `application/wasm`, which Python's
`http.server` does):

```bash
cd $BUILD_DIR/site && python3 -m http.server 8000   # then open http://localhost:8000/
```

Page parameters (all optional; the full list is at the top of `index.html`):
`variant=<name>`, `autocam=0|1`, `intro=<s>`, `substeps=auto|N`, `ipf=0|1`, `speed=<f>`,
`quality=auto|low|high`, `res=WxH` (fixed resolution), `maxpx=<n>`, `shadows=0|1`, `shadowres=<n>`,
`msaa=<n>`, `particles=<f>`, `log=0|1`, `loglevel=...`.
`quality=auto` (default) picks the low preset (about 640x360, no shadows, no MSAA, half the
particles) when WebGL runs on a software renderer (SwiftShader, llvmpipe), i.e. without a GPU.

- The page passes the engine its command line in `Module.arguments` (`--runscene missions303
  --datadir /data --savedir /save --windowed --resolution <W>x<H> -graphics gl33`) and the autocam,
  substep, IPF and speed switches as environment variables (below).
- **Variant:** `?variant=<name>` fetches `variants/<name>.json` and writes its files under `/save`
  before start-up. The engine searches the save dir before the data dir (PhysFS), so they replace
  the pack's AI scripts, scene and save. An unknown name starts the pack's own variant.
- **Canvas:** it fills the window below the status line; the engine renders at its CSS size x
  `devicePixelRatio` (capped at `maxpx` pixels, default 2560x1440). On a resize or zoom the page calls
  `Module._acweb_resize(w, h)` (device pixels), which resizes the canvas backing store and the
  engine's viewport through `SDL_SetWindowSize` and the normal resolution-change path.
- **Settings:** before start-up the page writes `/save/colobot.ini` (shadows on, shadow map 1024,
  MSAA 2, particle density 1, terrain shadows off; the rest are engine defaults) and creates
  `/save/savegame/Player` (the player profile's `.gam` files).
- **Outcome:** at the end of the battle the engine calls `Module.onGameResult('WIN'|'LOSE',
  gameSeconds)` (game time since the level loaded); the page shows it over the canvas, then `Module.onExit(code)` fires (code 0 either
  way). Test drivers can read `window.acweb` (`state`, `result`, `gameSeconds`, `exitCode`, `size`).
- No COOP/COEP headers are needed: the build has no threads.

Headless under Node (the simulation only, as fast as it goes):

```bash
mkdir -p run/save && cd run
node $BUILD_DIR/engine/colobot-node.js --runscene missions303 -headless \
  --datadir $BUILD_DIR/stage/data --savedir save --loglevel info 2> game.log
```

It exits with the game's exit code. Engine environment switches (all off natively by default):

| Variable | What | Page |
|---|---|---|
| `COLOBOT_SUBSTEPS=N\|auto` | split each frame's simulation update into N substeps (`CApplication::UpdateSimulation`): each is a whole stock update (EVENT_FRAME + `CEngine::FrameUpdate`) with 1/N of the time; render once. `auto`: ~`COLOBOT_SUBSTEP_TARGET` (0.0056, a native headless step) game-s each, at most `COLOBOT_SUBSTEPS_MAX` (12), within `COLOBOT_SUBSTEP_BUDGET_MS` (9) of wall time per frame (about 10 at 60 fps on a desktop CPU: ~0.9 ms each), but never a step coarser than `COLOBOT_SUBSTEP_MAXSTEP` (0.067, phase b's 60-fps step; 0 = off), even over the budget | `substeps=` (default auto) |
| `COLOBOT_IPF_SCALE=1` | CBOT instructions per (sub)step × max(1, step / `COLOBOT_IPF_REF`), REF 0.005 game-s (v5-duo native headless: ~760 fps × speed 4) | `ipf=` (default 1) |
| `COLOBOT_SPEED=<f>` | game speed of autocolobot mode (default 4) | `speed=` (default 4; 2 on the low preset, i.e. no GPU) |
| `COLOBOT_FIXED_FRAME=1/60` | every frame advances 1/60 s of real time instead of the clock's: Node then steps exactly like a 60-fps browser, at full speed | — |
| `COLOBOT_SEED=<n>` | seed `rand()`. Unseeded, fixed-frame as-is games repeated exactly. Seeded runs are not fully repeatable either: the same seed, build and switches matched for ~4 game-min, then diverged in the queen fight (cause not found), so batch games are independent samples | — |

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

## What differs from the native build

| Area | Web build | Where |
|---|---|---|
| Libraries | Emscripten ports: SDL2, SDL2_image (png), SDL2_ttf, libpng, zlib, Boost 1.83 headers | `cmake/emscripten.cmake` |
| PhysFS | 3.2.0 built from source (FetchContent), directories only (no archivers, so no zip mods) | `cmake/emscripten.cmake` |
| Boost.Filesystem | `std::filesystem` (the web build is C++17); native keeps Boost | `src/common/filesystem.h` |
| Sound | none: `OPENAL_SOUND=OFF`, libsndfile stubbed (opening a sound fails) | `lib/webstubs/sndfile.h` |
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
