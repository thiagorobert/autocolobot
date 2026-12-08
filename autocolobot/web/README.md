# autocolobot in the browser (WebAssembly)

The same engine as the native runs (Colobot: Gold Edition 0.1.12 + the autocolobot patches),
compiled with Emscripten to WebAssembly and rendering through WebGL 2. Phase (a): the engine
builds for the web, plays a Volcano battle headless under Node, and boots in a browser to its
main loop. The rendering fixes (phase b), the autonomous-fight tuning (c) and the real page (d)
come later.

## Build

Needs an Emscripten SDK (tested with emcc 7.0.3), CMake ≥ 3.14, Python 3 and network access on
the first build (Emscripten ports, PhysFS 3.2.0 source, Boost 1.83 headers).

```bash
EMSDK=/path/to/emsdk BUILD_DIR=/path/outside/git autocolobot/web/build.sh   # engine + data + site
autocolobot/web/build.sh engine|data|site                                   # one step
```

- `engine`: `emcmake cmake autocolobot/colobot` + `make colobot colobot-node` in `$BUILD_DIR/engine`
  (niced, `-j$JOBS`, default 4). The Emscripten branch of the CMake build is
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

Page parameters: `?autocam=0|1&intro=<s>&res=WxH&loglevel=info`. The page passes the engine its
command line in `Module.arguments` (`--runscene missions303 --datadir /data --savedir /save
--windowed --resolution 1280x720 -graphics gl33`) and the autocam switches as environment
variables. No COOP/COEP headers are needed: the build has no threads.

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
| Graphics | GL 3.3 device only, on a WebGL 2 (OpenGL ES 3.0) context; gl14/gl21 and EXT framebuffers not built; the GL version is reported as 3.3; GLEW is Emscripten's emulation; wireframe/debug-line calls are no-ops | `glutil.cpp`, `gl33device.cpp`, `glframebuffer.*` |
| Shaders | GLSL 330 → GLSL ES 3.00 at pack time; the engine source is unchanged | `gl33_to_es3.py` |
| Main loop | `CApplication::Frame()` called by `emscripten_set_main_loop_arg` (requestAnimationFrame in a browser, setImmediate when headless); the native loop calls the same `Frame()` | `app.cpp` |
| Threads | none: `CResourceOwningThread::Start()` runs the function inline | `resource_owning_thread.h` |
| Crash handlers | no signal handlers | `main.cpp` |
| Timing | `emscripten_get_now()` (sub-ms) instead of `SDL_GetTicks()`; one frame advances at most 0.1 s of real time (a hidden tab pauses the game instead of jumping) | `system_other.cpp`, `app.cpp` |
| System dialogs | logged, answered OK (no stdin prompt) | `system_other.cpp` |
| Logs | console (stderr); `ACWEB fps= step=` every 2.5 real s | `app.cpp` |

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
