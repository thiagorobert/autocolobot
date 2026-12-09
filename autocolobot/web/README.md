# autocolobot in the browser (WebAssembly)

The same engine as the native runs (Colobot: Gold Edition 0.1.12 + the autocolobot patches),
compiled with Emscripten to WebAssembly and rendering through WebGL 2. Phase (a): the engine
builds for the web, plays a Volcano battle headless under Node, and boots in a browser to its
main loop. Phase (b): rendering on WebGL 2 without errors (shadows, anisotropy, particle fade),
the canvas sized to the page and devicePixelRatio, web settings, and the outcome on the page.
The autonomous-fight tuning (c) and the real page (d) come later.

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
  `v5-dry-ants`) into `$BUILD_DIR/stage/data`, then packs them into `colobot.data` +
  `colobot-data.js` (Emscripten's `file_packager`). `STAGE_ALL=1` stages the whole data dir instead.
- `site`: `index.html`, the engine and the pack in `$BUILD_DIR/site`, and their sizes (raw, gzip, brotli).

The native build is unchanged: plain `cmake` never reads the Emscripten branch.

## Run

In a browser (any static server; `.wasm` must be served as `application/wasm`, which Python's
`http.server` does):

```bash
cd $BUILD_DIR/site && python3 -m http.server 8000   # then open http://localhost:8000/
```

Page parameters (all optional; the full list is at the top of `index.html`):
`autocam=0|1`, `intro=<s>`, `quality=auto|low|high`, `res=WxH` (fixed resolution), `maxpx=<n>`,
`shadows=0|1`, `shadowres=<n>`, `msaa=<n>`, `particles=<f>`, `log=0|1`, `loglevel=...`.
`quality=auto` (default) picks the low preset (about 640x360, no shadows, no MSAA, half the
particles) when WebGL runs on a software renderer (SwiftShader, llvmpipe), i.e. without a GPU.

- The page passes the engine its command line in `Module.arguments` (`--runscene missions303
  --datadir /data --savedir /save --windowed --resolution <W>x<H> -graphics gl33`) and the autocam
  switches as environment variables.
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

It exits with the game's exit code. Settings come from `colobot.ini` in the save dir (`--savedir`;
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
