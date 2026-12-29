#!/usr/bin/env bash
# Build autocolobot for the web (Emscripten + WebGL 2). See README.md in this directory.
#
#   autocolobot/web/build.sh [engine|data|site|play|duel|live|replay|all] (default: all)
#
# Steps:
#   engine  emcmake cmake + make: colobot.js/.wasm (browser) and colobot-node.js/.wasm (headless
#           under Node) in $BUILD_DIR/engine.
#   data    stage the files a Volcano battle needs into $BUILD_DIR/stage/data (the subset in
#           data-manifest.txt, the GL 3.3 shaders converted to GLSL ES 3.00, the volcano-arena
#           files and the $VARIANT overlay), then pack them into colobot.data with file_packager.
#   sound   the sound pack and the music into $BUILD_DIR/sound (sound/build_sounds.py; numpy + ffmpeg).
#   site    the battle page: index.html (mode battle), the engine, the pack and the variants under
#           content-hashed names in $BUILD_DIR/site (make_site.py; serve it, or deploy it: README.md).
#   play    the full game: the stock data (no volcano files; the sounds are the sound pack) + the English help packed
#           into $BUILD_DIR/pack-play, and the page (mode play) in $BUILD_DIR/play.
#   duel    the duel (the code battle: Blue vs Red on the stock code-battle map, both scripted; codebattle/):
#           its data (data-manifest-duel.txt + what codebattle/tools/install_cb.sh installs) packed into
#           $BUILD_DIR/pack-duel, and the page (mode duel) in $BUILD_DIR/duel. DUEL_VARIANT (default quick-A1) is
#           the pack's game, DUEL_VARIANTS (default "quick-B1 quick-CA quick-BC quick-RA quick-BR quick-RC quick-WA quick-BW quick-WR stock-A1") the ?variant= ones.
#           DUEL_LONG_VARIANTS (default: the long-map twin of every one of those, long-<name>; "" = none) are the
#           same games on the long map (codebattle level005, ?map=long): what they share (the level, the programs
#           with the map's numbers) is one file, variants/long-base.json, and each one's own JSON only its save.
#   live    the live page (live/live.html: an always-on channel of duels on the UTC clock, README "The live page"):
#           the duel site ($BUILD_DIR/duel: run duel first) with its page as stage.html and the live page as
#           index.html, in $BUILD_DIR/live. The matches are live/schedule.json (live/make_schedule.py plays them);
#           LIVE_SHARE = the image for link previews (live/make_share.py; default $BUILD_DIR/share/share.jpg if there),
#           LIVE_BASE_URL its address' prefix, LIVE_STALE=1 = build with a table played on other programs.
#   replay  after a change to the engine or codebattle/: the live table's games played again on this build's instrument
#           (live/make_schedule.py replay; 3 at a time, LIVE_JOBS) and compared: "replay: identical" or "replay: N
#           changed" (exit 1; LIVE_UPDATE=1 writes the new results into the table). Resumable. Run engine and duel first.
#   trailer the trailer's web versions into $BUILD_DIR/trailer-web, from TRAILER_SRC (the cut, an .mp4 outside git; ffmpeg
#           with libx264): 1080p and 720p (H.264 high, yuv420p, AAC, faststart), a poster and the card's small picture.
#           site and duel ship it if it is there (a button "Trailer"; without it the pages have none), live takes the duel's.
#   share   the live page's image for link previews, $BUILD_DIR/share/share.jpg: one frame of the duel site rendered
#           now (capture/capture.mjs: headless Chrome on the GPU, CHROME / EMSDK_NODE as there) with the page's name
#           on it (live/make_share.py; Pillow). Run duel first, live after.
#   all     engine, data, sound, site, play, duel (not live: its table is played first).
#
# Env:
#   EMSDK      emsdk checkout (its emsdk_env.sh is sourced); default: emcc already on PATH
#   BUILD_DIR  output root, outside git (default: <repo>-web-build next to the repo)
#   VARIANT    volcano-arena variant overlaid on the base files, the page's default (default v5-duo; "base" = none)
#   VARIANTS   more variants the page offers with ?variant=<name> (default "v5-dry-ants v5-aim2 v5-pace"; "" = none):
#              each one's files that differ from the pack (AI scripts, scene, data.sav) go to
#              site/variants/<name>.json, which the page writes over /save (searched first) before start-up
#   JOBS       parallel compile jobs (default 4); everything runs under nice -n 19
#   BUILD_TYPE CMake build type (default Release)
#   STAGE_ALL  1 = stage the whole data dir instead of the manifest subset (to find missing files)
#   OPT_TEXTURES  0 = leave the duel pack's textures as they are (default 1: opt_textures.py, needs Pillow)
#   ONE_FONT   0 = the duel pack keeps the bold, italic and mono font faces (default 1: the regular face stands in)
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)              # repo root
ENGINE_SRC=$ROOT/autocolobot/colobot
DATA_SRC=$ENGINE_SRC/data
VA=$ROOT/volcano-arena

BUILD_DIR=${BUILD_DIR:-$ROOT-web-build}
VARIANT=${VARIANT:-v5-duo}
VARIANTS=${VARIANTS-v5-dry-ants v5-aim2 v5-pace}
DUEL_VARIANT=${DUEL_VARIANT:-quick-A1}
DUEL_VARIANTS=${DUEL_VARIANTS-quick-B1 quick-CA quick-BC quick-RA quick-BR quick-RC quick-WA quick-BW quick-WR quick-RW stock-A1}
DUEL_LONG_VARIANTS=${DUEL_LONG_VARIANTS-$(for v in $DUEL_VARIANT $DUEL_VARIANTS; do printf 'long-%s ' "$v"; done)}
# (round 11) plus the evolved teams' games kept in codebattle/evo/games/<name>/game.json (stock map only: no long twin)
# (int19) not every game kept there goes on the page. (int20) The Phazer and the towers are approved for the public
# (12-26), and every game plays the public rules (codebattle/rules/default), so each game here was looked at again
# under them and its caption says what is seen on its seed: round 44's long-map game on seed 2104 (Phazers at 6:30
# and 7:07, the second ends the game at 9:17), evo-sentry (a tower shoots a gun down at 1:14), Fort v Keep on the
# long map (towers on both sides, a flyer down at 5:09, a gun at 7:50) and Bank v Relay (two of the table's new
# teams). Left out: evo-phazer, evo-tracks, evo40-* (older programs' showpieces), round 47's two long-map games (what
# their captions say is not seen under these rules) and every game that names rules of its own (evo49-*, evo50-*:
# trials; the index step below refuses them).
DUEL_EVO_VARIANTS=${DUEL_EVO_VARIANTS-evo-champions evo-dart evo-fleet evo-vanguard evo44-bank-column evo44-column-sky evo44-sky-bank evo44-column-sky-long evo47-newcomer-champion evo-sentry t51-fort-keep-long t51-bank-relay}
DUEL_VARIANTS="$DUEL_VARIANTS $DUEL_EVO_VARIANTS"
# (int19) the game of an address that names none (no variant, seed or map): <variant>:<seed>, one of the page's games.
# (int20) Hawk v Rush on the river, seed 2108, 6:52: a flyer and a tracked gun destroy each other at 1:41, a tracked
# gun shoots a wheeled one at 3:10, a second flyer is built at 5:09 and the guns meet again at 5:31; three kinds of
# armed robots, both sides lose some, no robot stuck. (int19's was Rush v Skyrush, seed 2103: 200 s under these rules.)
# "" = as before: the pack's game with a new seed each visit (Blitz v Hawk, which Hawk wins on every seed).
export DUEL_FEATURED=${DUEL_FEATURED-quick-BR:2108}
JOBS=${JOBS:-4}
BUILD_TYPE=${BUILD_TYPE:-Release}
STEP=${1:-all}

if [ -n "${EMSDK:-}" ]; then
  # shellcheck disable=SC1091
  source "$EMSDK/emsdk_env.sh" >/dev/null 2>&1
fi
command -v emcc >/dev/null || { echo "emcc not found: set EMSDK=<emsdk dir> or put emcc on PATH" >&2; exit 1; }
EMROOT=$(dirname "$(command -v emcc)")
NICE=(nice -n 19)

build_engine() {
  local b=$BUILD_DIR/engine
  mkdir -p "$b"
  echo "== engine: $b (emcc $(emcc --version | head -1 | grep -o '[0-9]*\.[0-9]*\.[0-9]*' | head -1), -j$JOBS)"
  # Build the Emscripten ports first (a no-op once cached): on an empty cache, parallel make jobs
  # race for the cache lock ("attempt to lock the cache while a parent process is holding the lock").
  # The list matches WEB_PORT_FLAGS in cmake/emscripten.cmake.
  "${NICE[@]}" embuilder build sdl2 sdl2_image:formats=png sdl2_ttf libpng zlib boost_headers > "$b/embuilder.log" 2>&1 \
    || { tail -20 "$b/embuilder.log"; exit 1; }
  (cd "$b" && "${NICE[@]}" emcmake cmake "$ENGINE_SRC" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -Wno-dev > configure.log 2>&1) \
    || { tail -30 "$b/configure.log"; exit 1; }
  (cd "$b" && "${NICE[@]}" make -j"$JOBS" colobot colobot-node > build.log 2>&1) \
    || { grep -E "error|undefined" "$b/build.log" | head -40; exit 1; }
  ls -l "$b"/colobot.js "$b"/colobot.wasm "$b"/colobot-node.js "$b"/colobot-node.wasm
}

# Copy one manifest entry (a path relative to $DATA_SRC; shell globs allowed) into $1.
copy_entry() {
  local dst=$1 pat=$2 f found=0
  for f in $DATA_SRC/$pat; do
    [ -e "$f" ] || continue
    found=1
    mkdir -p "$dst/$(dirname "${f#$DATA_SRC/}")"
    cp -r "$f" "$dst/${f#$DATA_SRC/}"
  done
  [ $found = 1 ] || { echo "manifest entry matches nothing: $pat" >&2; exit 1; }
}

# Overlay a variant dir and, first, its `parent` variants (as run_volcano.sh does).
overlay_variant() {
  local v=$1 data=$2 p
  local vd=$VA/variants/$v
  [ -d "$vd" ] || { echo "no variant dir $vd" >&2; exit 1; }
  if [ -f "$vd/parent" ]; then
    while read -r p; do [ -n "$p" ] && overlay_variant "$p" "$data"; done < "$vd/parent"
  fi
  [ -d "$vd/ai" ] && cp "$vd"/ai/*.txt "$data/ai/"
  [ -f "$vd/scene/scene.txt" ] && cp "$vd/scene/scene.txt" "$data/levels/missions/chapter003/level003/scene.txt"
  [ -f "$vd/savegame/data.sav" ] && cp "$vd/savegame/data.sav" "$data/savegame/thiago/saveTropica3/data.sav"
  return 0
}

# The volcano files a variant sets: base files, then the variant chain (as build_data and run_volcano.sh).
stage_variant() {
  local v=$1 dst=$2
  mkdir -p "$dst/ai" "$dst/levels/missions/chapter003/level003" "$dst/savegame/thiago/saveTropica3"
  cp "$VA/scene/scene.txt" "$dst/levels/missions/chapter003/level003/scene.txt"
  cp "$VA"/ai/*.txt "$dst/ai/"
  cp "$VA/savegame/data.sav" "$dst/savegame/thiago/saveTropica3/data.sav"
  [ "$v" = base ] || overlay_variant "$v" "$dst"
}

# variant_json <dir> <staged data> <out.json> <name> [<base.json>]: {"variant", "files": {path: content}} with the
# files of <dir> that differ from the staged data (latin-1 text: one char per byte). With <base.json> (another
# variant file, which the page writes first): only what differs from the staged data with the base's files over it,
# and "base": its name.
variant_json() {
  python3 -I - "$1" "$2" "$3" "$4" "${5:-}" <<'PY'
import json, os, sys
src, data, out, name, basef = sys.argv[1:6]
base = json.load(open(basef)) if basef else None
files = {}
for root, _, names in os.walk(src):
    for n in names:
        rel = os.path.relpath(os.path.join(root, n), src)
        new = open(os.path.join(src, rel), 'rb').read()
        old_path = os.path.join(data, rel)
        if base and rel in base['files']:
            if base['files'][rel].encode('latin-1') != new:
                files[rel] = new.decode('latin-1')
        elif not os.path.exists(old_path) or open(old_path, 'rb').read() != new:
            files[rel] = new.decode('latin-1')
doc = {'variant': name, 'files': files}
if base:
    doc['base'] = base['variant']
json.dump(doc, open(out, 'w'), sort_keys=True)
print('   variant %s: %d files differ from the pack (%s)' % (name, len(files), ', '.join(sorted(files))))
PY
}

# site/variants/<v>.json for each of $VARIANTS: {"variant", "files": {path: content}} with the files that
# differ from the default pack (latin-1 text: one char per byte), plus index.json {default, variants}.
build_variants() {
  local data=$1 out=$2 v tmp
  rm -rf "$out"; mkdir -p "$out"
  for v in $VARIANTS; do
    [ "$v" = "$VARIANT" ] && continue
    tmp=$(mktemp -d)
    stage_variant "$v" "$tmp"
    variant_json "$tmp" "$data" "$out/$v.json" "$v"
    rm -rf "$tmp"
  done
  python3 -I -c 'import json, sys; print(json.dumps({"default": sys.argv[1], "variants": sys.argv[1:]}))' \
    "$VARIANT" $(for v in $VARIANTS; do [ "$v" = "$VARIANT" ] || echo "$v"; done) > "$out/index.json"
}

build_data() {
  local stage=$BUILD_DIR/stage data
  data=$stage/data
  echo "== data: $data (variant $VARIANT)"
  rm -rf "$stage"
  mkdir -p "$data" "$stage/save"
  if [ "${STAGE_ALL:-0}" = 1 ]; then
    for d in ai fonts icons levels models sounds textures; do cp -r "$DATA_SRC/$d" "$data/"; done
  else
    local line
    while read -r line; do
      line=${line%%#*}; line=$(echo "$line" | xargs)
      [ -n "$line" ] && copy_entry "$data" "$line"
    done < "$HERE/data-manifest.txt"
  fi
  mkdir -p "$data/mods"
  # Shaders: the engine reads shaders/gl33/*.glsl; ship them as GLSL ES 3.00.
  python3 "$HERE/gl33_to_es3.py" "$ENGINE_SRC/src/graphics/opengl/shaders/gl33" "$data/shaders/gl33"
  # Volcano arena: scene, heightmap, AI scripts, the autocolobot save. Of the save only data.sav
  # is read (the bots' programs are the ai/*.txt scripts). On the web the save lives in the data
  # dir; /save starts empty (a page may write a data.sav there: the save dir is searched first).
  cp "$VA/scene/scene.txt" "$data/levels/missions/chapter003/level003/scene.txt"
  mkdir -p "$data/textures" "$data/ai"
  cp "$VA/textures/relief_volcano_big.png" "$data/textures/"
  cp "$VA"/ai/*.txt "$data/ai/"
  mkdir -p "$data/savegame/thiago/saveTropica3"
  cp "$VA/savegame/data.sav" "$data/savegame/thiago/saveTropica3/data.sav"
  [ "$VARIANT" = base ] || overlay_variant "$VARIANT" "$data"

  echo "   staged: $(find "$data" -type f | wc -l) files, $(du -sh "$data" | cut -f1)"
  local b=$BUILD_DIR/pack
  mkdir -p "$b"
  build_variants "$data" "$b/variants"
  pack_data "$data" "$b"
}

# The duel (codebattle/README.md): the stock code-battle map (levels/battles), Blue vs Red, both teams scripted.
# The battle's own files (the save, the level, the installed ai/cb_*.txt) are what tools/install_cb.sh writes
# into a save dir; here they go into the data dir (as the volcano files do). $DUEL_VARIANT is the pack's game,
# $DUEL_VARIANTS the others the page offers with ?variant= (only their data.sav differs).
install_duel() {
  local v=$1 dst=$2 tmp
  tmp=$(mktemp -d)
  if [ -f "$ROOT/codebattle/evo/games/$v/game.json" ]; then
    # (round 11) an evolved team's game: the genomes' programs and the save, written by the evolution's assembler
    python3 "$ROOT/codebattle/tools/evo/evo.py" install --state "$tmp/state" --game "$ROOT/codebattle/evo/games/$v/game.json" \
      --out "$tmp/codebattle/save"
  else
    # (flycost trial) fc<build>x<drain>-<game>: that game under the rule (codebattle/rules/README.md); the page
    # sets the engine's side of it from the name
    local fcenv=()
    if [[ "$v" =~ ^fc([0-9.]+)x([0-9.]+)-(.+)$ ]]; then
      fcenv=(COLOBOT_RULES=flycost COLOBOT_FLY_BUILD=${BASH_REMATCH[1]} COLOBOT_FLY_DRAIN=${BASH_REMATCH[2]}); v=${BASH_REMATCH[3]}
    fi
    env "${fcenv[@]}" CB_SAVEDIR=$tmp/codebattle/save "$ROOT/codebattle/tools/install_cb.sh" "$v" > /dev/null
  fi
  mkdir -p "$dst"
  cp -r "$tmp/codebattle/save/." "$dst/"
  rm -rf "$tmp"
}

build_duel_data() {
  local stage=$BUILD_DIR/stage-duel data line d v tmp
  data=$stage/data
  echo "== duel data: $data (variant $DUEL_VARIANT)"
  rm -rf "$stage"
  mkdir -p "$data/mods" "$stage/save"
  if [ "${STAGE_ALL:-0}" = 1 ]; then
    for d in ai fonts icons models textures; do cp -r "$DATA_SRC/$d" "$data/"; done
    mkdir -p "$data/levels"; cp -r "$DATA_SRC/levels/battles" "$data/levels/"
    find "$data/levels" -type d -name po -prune -exec rm -rf {} +
    find "$data" -name CMakeLists.txt -delete
  else
    while read -r line; do
      line=${line%%#*}; line=$(echo "$line" | xargs)
      [ -n "$line" ] && copy_entry "$data" "$line"
    done < "$HERE/data-manifest-duel.txt"
  fi
  python3 "$HERE/gl33_to_es3.py" "$ENGINE_SRC/src/graphics/opengl/shaders/gl33" "$data/shaders/gl33"
  install_duel "$DUEL_VARIANT" "$data"
  # What the duel loads only once a unit type or an effect first appears (models, textures), for the engine to load
  # with the level instead (CEngine::AcPreload; capture/preload-list.sh makes the list from the engine's log).
  grep -v '^#' "$HERE/preload-duel.txt" > "$data/preload.txt"
  # The big opaque textures as 256-colour PNGs: ~2.9 MB less on the wire (OPT_TEXTURES=0: as they are).
  [ "${OPT_TEXTURES:-1}" = 0 ] || python3 "$HERE/opt_textures.py" "$data"
  # Fonts: the engine opens all its faces at start-up, but the duel has no interface (the page's own HTML shows the
  # names and the result). The regular face stands in for bold, italic and the two mono ones: five equal files
  # side by side in the pack cost the wire one (brotli), ~0.9 MB less. ONE_FONT=0: the real faces.
  if [ "${ONE_FONT:-1}" != 0 ]; then
    for f in dvu_sans_bold dvu_sans_italic dvu_sans_mono dvu_sans_mono_bold; do
      [ -f "$data/fonts/$f.ttf" ] && cp "$data/fonts/dvu_sans.ttf" "$data/fonts/$f.ttf"
    done
  fi
  echo "   staged: $(find "$data" -type f | wc -l) files, $(du -sh "$data" | cut -f1)"
  local b=$BUILD_DIR/pack-duel
  rm -rf "$b/variants"; mkdir -p "$b/variants"
  for v in $DUEL_VARIANTS; do
    [ "$v" = "$DUEL_VARIANT" ] && continue
    tmp=$(mktemp -d)
    install_duel "$v" "$tmp"
    variant_json "$tmp" "$data" "$b/variants/$v.json" "$v"
    rm -rf "$tmp"
  done
  # The long map's games: long-base.json = what the first of them installs less its save (the level and the
  # programs with the map's numbers are the same for all of them), then each one's own file against that.
  local lb=
  for v in $DUEL_LONG_VARIANTS; do
    tmp=$(mktemp -d)
    install_duel "$v" "$tmp"
    if [ -z "$lb" ]; then
      lb=$b/variants/long-base.json
      mv "$tmp/savegame" "$tmp.save"
      variant_json "$tmp" "$data" "$lb" long-base
      mv "$tmp.save" "$tmp/savegame"
    fi
    variant_json "$tmp" "$data" "$b/variants/$v.json" "$v" "$lb"
    rm -rf "$tmp"
  done
  export EVO_TMP=$(mktemp -d)
  # (int19) env: a game kept with trial rules (game.json "rules") hands them to the page's engine (index.html, variants.env)
  python3 -I -c 'import json, os, subprocess, sys
n = sys.argv.index("--"); names = sys.argv[3:n]; labels = {}; env = {}; seeds = {}
for v in names:
    f = os.path.join(sys.argv[1], v, "game.json")
    if os.path.isfile(f) and json.load(open(f)).get("seed"): seeds[v] = int(json.load(open(f))["seed"])   # (int20) the seed its caption is about
    if os.path.isfile(f) and json.load(open(f)).get("label"): labels[v] = json.load(open(f))["label"]
    if os.path.isfile(f) and json.load(open(f)).get("rules"):
        # (int20) the public pages play one rule set, codebattle/rules/default; a game kept with rules of its own is the
        # showpiece of a trial: DUEL_TRIAL_GAMES=1 builds a page with it (for the LAN, never to publish)
        if os.environ.get("DUEL_TRIAL_GAMES") != "1": sys.exit("%s names rules of its own (game.json): not a game for a public page (DUEL_TRIAL_GAMES=1 for a LAN page)" % v)
        env[v] = json.loads(subprocess.check_output([sys.executable, os.path.join(sys.argv[1], "..", "..", "tools", "evo", "evo.py"), "gameenv", "--state", os.environ["EVO_TMP"], "--game", f]))
d = {"default": sys.argv[2], "variants": names}
if labels: d["labels"] = labels
if env: d["env"] = env
if seeds: d["seeds"] = seeds
ft = os.environ.get("DUEL_FEATURED", "")
if ft:
    fv, fs = ft.rsplit(":", 1)
    if fv not in names: sys.exit("DUEL_FEATURED: %s is not among the games of the page" % fv)
    d["featured"] = {"variant": fv, "seed": int(fs)}
if sys.argv[n + 1:]: d["bases"] = sys.argv[n + 1:]
print(json.dumps(d))' \
    "$ROOT/codebattle/evo/games" "$DUEL_VARIANT" "$DUEL_VARIANT" $(for v in $DUEL_VARIANTS; do [ "$v" = "$DUEL_VARIANT" ] || echo "$v"; done) $DUEL_LONG_VARIANTS \
    -- ${lb:+long-base} > "$b/variants/index.json"
  rm -rf "$EVO_TMP"
  pack_data "$data" "$b"
}

# file_packager $1 (a staged data dir) -> $2/colobot.data + colobot-data.js. Run from $2 with relative
# names, so the loader names the package "colobot.data", not a build path.
pack_data() {
  local data=$1 b=$2
  (cd "$b" && "${NICE[@]}" python3 "$EMROOT/tools/file_packager.py" colobot.data \
      --preload "$data@/data" --js-output=colobot-data.js --no-node > file_packager.log 2>&1) \
    || { cat "$b/file_packager.log"; exit 1; }
  ls -l "$b/colobot.data" "$b/colobot-data.js"
}

# The full game's data: what the native install puts in share/games/colobot with TRANSLATIONS=OFF
# (data/CMakeLists.txt): ai fonts icons models textures levels (minus po/), mods/ (empty), the English help
# laid out as data/help/CMakeLists.txt installs it (help/E/{,cbot,object,programs}), the shaders as GLSL ES.
# No sounds here (the pages share the sound pack: build_sound) and no volcano files.
build_play_data() {
  local stage=$BUILD_DIR/stage-play data
  data=$stage/data
  echo "== play data: $data"
  rm -rf "$stage"
  mkdir -p "$data/mods" "$data/help/E"
  local d
  for d in ai fonts icons models textures levels; do cp -r "$DATA_SRC/$d" "$data/"; done
  find "$data/levels" -type d -name po -prune -exec rm -rf {} +
  find "$data" -name CMakeLists.txt -delete
  local cat sub
  for cat in bots:object cbot:cbot generic: object:object programs:programs; do
    sub=${cat#*:}; cat=${cat%%:*}
    mkdir -p "$data/help/E/$sub"
    cp "$DATA_SRC/help/$cat/E/"* "$data/help/E/$sub/"
  done
  python3 "$HERE/gl33_to_es3.py" "$ENGINE_SRC/src/graphics/opengl/shaders/gl33" "$data/shaders/gl33"
  echo "   staged: $(find "$data" -type f | wc -l) files, $(du -sh "$data" | cut -f1)"
  mkdir -p "$BUILD_DIR/pack-play"
  pack_data "$data" "$BUILD_DIR/pack-play"
  # The community levels (mods/catalog.json, the entries with "bundle": true): one pack each next to the game's,
  # fetched by the page when the player asks for it (make_levels.py). Not in the game's pack: the first download
  # stays as it is.
  rm -rf "$BUILD_DIR/pack-play/levels"
  python3 -I "$HERE/make_levels.py" --catalog "$ROOT/mods/catalog.json" --repo "$ROOT" --out "$BUILD_DIR/pack-play/levels"
}

# build_site battle|play: the page, the engine and the pack (+ the variants) under content-hashed names
# in $BUILD_DIR/site or $BUILD_DIR/play. The page's source link names the commit; build from a clean tree.
build_site() {
  local mode=$1 s pack commit dirty=()
  case $mode in
    play) s=$BUILD_DIR/play; pack=$BUILD_DIR/pack-play ;;
    duel) s=$BUILD_DIR/duel; pack=$BUILD_DIR/pack-duel ;;
    *) s=$BUILD_DIR/site; pack=$BUILD_DIR/pack ;;
  esac
  echo "== $mode site: $s"
  commit=$(git -C "$ROOT" rev-parse HEAD)
  if ! git -C "$ROOT" diff --quiet HEAD -- autocolobot/colobot autocolobot/web volcano-arena codebattle mods; then
    echo "   WARNING: uncommitted changes: the page's source link (commit $commit) won't match this build" >&2
    dirty=(--dirty)
  fi
  # (int17) the duel's games are installed under codebattle/rules/default unless COLOBOT_RULES is set; the page gives
  # the engine the same. COLOBOT_RULES= (empty) builds the stock rules; any other set is for the runners, not a page.
  local rulesarg=()
  if [ -z "${COLOBOT_RULES+x}" ]; then rulesarg=(--rules "$ROOT/codebattle/rules/default")
  elif [ -n "$COLOBOT_RULES" ] && [ "$COLOBOT_RULES" != none ]; then echo "build.sh: COLOBOT_RULES must be unset (the duel's rules) or empty (the stock rules) for a page" >&2; exit 1; fi
  rm -rf "$s"
  [ -f "$BUILD_DIR/sound/sounds.json" ] || echo "   no sound pack ($BUILD_DIR/sound; build.sh sound): the page will be silent" >&2
  python3 -I "$HERE/make_site.py" --mode "$mode" --engine "$BUILD_DIR/engine" --pack "$pack" --page "$HERE/index.html" \
    --out "$s" --commit "$commit" --node "${EMSDK_NODE:-$(command -v node || true)}" \
    --sound "$BUILD_DIR/sound" --sound-js "$HERE/acsound.js" --cam-js "$HERE/accam.js" \
    --trailer "$BUILD_DIR/trailer-web" --trailer-js "$HERE/actrailer.js" --auto "$HERE/auto/levels" "${rulesarg[@]}" "${dirty[@]}"
  echo "   serve: (cd $s && python3 -m http.server 8000) -> http://localhost:8000/ ; deploy: deploy-thiago-pub.sh (README.md)"
}

# The sound pack (sound/build_sounds.py): synthesized sounds (sound/synth.py) and stock Colobot ones, brought to
# per-category loudness, Ogg Vorbis, one file + an index; and the music. Needs numpy and ffmpeg (libvorbis).
build_sound() {
  echo "== sound: $BUILD_DIR/sound"
  rm -rf "$BUILD_DIR/sound"
  "${NICE[@]}" python3 "$HERE/sound/build_sounds.py" --stock "$DATA_SRC/sounds" --out "$BUILD_DIR/sound"
}

# The live page: the duel site + live/live.html (make_live.py).
build_live() {
  local s=$BUILD_DIR/live commit dirty=() share=${LIVE_SHARE-$BUILD_DIR/share/share.jpg}
  echo "== live site: $s"
  [ -f "$BUILD_DIR/duel/site.json" ] || { echo "no duel site in $BUILD_DIR/duel: build.sh duel first" >&2; exit 1; }
  commit=$(git -C "$ROOT" rev-parse HEAD)
  [ "$(python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))["commit"])' "$BUILD_DIR/duel/site.json")" = "$commit" ] \
    || { echo "the duel site in $BUILD_DIR/duel was built from another commit: build.sh duel first" >&2; exit 1; }
  if ! git -C "$ROOT" diff --quiet HEAD -- autocolobot/colobot autocolobot/web volcano-arena codebattle mods; then
    echo "   WARNING: uncommitted changes: the page's source link (commit $commit) won't match this build" >&2
    dirty=(--dirty)
  fi
  [ "${LIVE_STALE:-0}" = 1 ] && dirty+=(--force-stale)
  # The table's games the duel site does not offer (the hand-written pairings the other way round): their files, made
  # as build_duel_data makes the duel's own, for the live site's stage only. The duel page's picker stays as it is.
  local extra=$BUILD_DIR/live-variants data=$BUILD_DIR/stage-duel/data lb=$BUILD_DIR/pack-duel/variants/long-base.json v tmp missing
  missing=$(python3 -I "$HERE/live/make_live.py" --missing --duel "$BUILD_DIR/duel" --schedule "$HERE/live/schedule.json")
  rm -rf "$extra"; mkdir -p "$extra"
  if [ -n "$missing" ]; then
    [ -d "$data" ] && [ -f "$lb" ] || { echo "no staged duel data in $BUILD_DIR/stage-duel (the table's extra games are made against it): build.sh duel first" >&2; exit 1; }
    for v in $missing; do
      tmp=$(mktemp -d)
      install_duel "$v" "$tmp"
      case $v in long-*) variant_json "$tmp" "$data" "$extra/$v.json" "$v" "$lb" ;; *) variant_json "$tmp" "$data" "$extra/$v.json" "$v" ;; esac
      rm -rf "$tmp"
    done
  fi
  python3 -I "$HERE/live/make_live.py" --duel "$BUILD_DIR/duel" --page "$HERE/live/live.html" --schedule "$HERE/live/schedule.json" \
    --schedule-js "$HERE/live/live-schedule.js" --out "$s" --commit "$commit" --share "$share" --base-url "${LIVE_BASE_URL:-}" --variants "$extra" --trailer-js "$HERE/actrailer.js" \
    --trees "codebattle=$(git -C "$ROOT" rev-parse HEAD:codebattle),engine=$(git -C "$ROOT" rev-parse HEAD:autocolobot/colobot/src)" "${dirty[@]}"
}

# Has an engine or codebattle/ change moved the live table? Its games played again on this build's instrument, compared
# with live/schedule.json: "replay: identical" (the table then records the new trees) or "replay: N changed" (exit 1;
# LIVE_UPDATE=1 takes the new results in the old order). Resumable: finished games are kept in $BUILD_DIR/sched.
build_replay() {
  local node=${NODE:-${EMSDK_NODE:-$(command -v node)}} up=()
  [ -f "$BUILD_DIR/engine/colobot-node.js" ] && [ -d "$BUILD_DIR/stage-duel/data" ] \
    || { echo "no instrument in $BUILD_DIR (engine/colobot-node.js, stage-duel/data): build.sh engine and duel first" >&2; exit 1; }
  [ "${LIVE_UPDATE:-0}" = 1 ] && up=(--update)
  NODE=$node BUILD_DIR=$BUILD_DIR python3 "$HERE/live/make_schedule.py" replay --out "$BUILD_DIR/sched" --jobs "${LIVE_JOBS:-3}" "${up[@]}"
}

# The trailer (actrailer.js): two sizes of the cut, the poster (the picture behind the video until it plays) and the
# card's small picture. Two passes each: the size is what is asked (about 9 MB and 4.5 MB for 29 s), and the bits go
# where the picture needs them (the blast, the title's fade). A key frame every two seconds: a jump lands near.
build_trailer() {
  local t=$BUILD_DIR/trailer-web src=${TRAILER_SRC:-} tmp
  [ -n "$src" ] || { echo "TRAILER_SRC=<the cut, a video file> is not set" >&2; exit 1; }
  [ -f "$src" ] || { echo "no trailer at $src" >&2; exit 1; }
  echo "== trailer: $t (from $src)"
  rm -rf "$t"; mkdir -p "$t"; tmp=$(mktemp -d)
  local n h v au lv
  for n in "1080 ${TRAILER_KBPS_1080:-2400} 128 4.0" "720 ${TRAILER_KBPS_720:-1150} 96 3.1"; do
    set -- $n; h=$1 v=$2 au=$3 lv=$4       # (levels 4.0 and 3.1: what every phone's and every old laptop's decoder takes)
    for pass in 1 2; do
      "${NICE[@]}" ffmpeg -v error -y -i "$src" -vf "scale=-2:$h:flags=lanczos" -c:v libx264 -preset veryslow -profile:v high -level "$lv" -pix_fmt yuv420p \
        -b:v "${v}k" -maxrate "$((v * 2))k" -bufsize "$((v * 4))k" -g 48 -keyint_min 24 -threads "$JOBS" -pass $pass -passlogfile "$tmp/p$h" \
        $( [ $pass = 1 ] && echo "-an -f null /dev/null" || echo "-c:a aac -b:a ${au}k -ac 2 -map_metadata -1 -movflags +faststart $t/trailer-$h.mp4" )
    done
  done
  ffmpeg -v error -y -ss "${TRAILER_POSTER_AT:-16}" -i "$src" -frames:v 1 -vf "scale=1280:-2:flags=lanczos" -q:v 5 "$t/trailer-poster.jpg"
  ffmpeg -v error -y -ss "${TRAILER_CARD_AT:-16}" -i "$src" -frames:v 1 -vf "scale=336:-2:flags=lanczos" -q:v 5 "$t/trailer-card.jpg"
  rm -rf "$tmp"
  python3 -I - "$t" "$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$t/trailer-1080.mp4")" <<'PY'
import json, os, sys
t, secs = sys.argv[1], float(sys.argv[2])
files = {'v1080': 'trailer-1080.mp4', 'v720': 'trailer-720.mp4', 'poster': 'trailer-poster.jpg', 'card': 'trailer-card.jpg'}
json.dump(dict(files, seconds=round(secs, 1)), open(os.path.join(t, 'trailer.json'), 'w'), indent=1)
for k, f in files.items(): print('   %-20s %9d bytes' % (f, os.path.getsize(os.path.join(t, f))))
PY
}

# The live page's share image: a reference frame of the duel site + the name (make_share.py).
build_share() {
  local s=$BUILD_DIR/share node=${EMSDK_NODE:-$(command -v node)}
  echo "== share image: $s"
  rm -rf "$s"; mkdir -p "$s"
  "${NICE[@]}" "$node" "$HERE/capture/capture.mjs" --site "$BUILD_DIR/duel" --out "$s/frame" --shots "$HERE/capture/shots-live-share.json" \
    --res 1200x630 --fps off > "$s/capture.log" 2>&1 || { tail -5 "$s/capture.log"; exit 1; }
  python3 -I "$HERE/live/make_share.py" --frame "$s/frame/05-firefight.png" --font "$DATA_SRC/fonts/dvu_sans_bold.ttf" --out "$s/share.jpg"
}

case $STEP in
  engine) build_engine ;;
  sound) build_sound ;;
  data) build_data ;;
  site) build_site battle ;;
  # (PLAY_KEEP_PACK=1: the page again on the game pack already in $BUILD_DIR/pack-play, e.g. after a change to the
  # page or to auto/levels alone; the pack, and so its name, stays what it was)
  play) if [ -z "${PLAY_KEEP_PACK:-}" ] || [ ! -f "$BUILD_DIR/pack-play/colobot.data" ]; then build_play_data; fi; build_site play ;;
  duel) build_duel_data; build_site duel ;;
  share) build_share ;;
  trailer) build_trailer ;;
  live) build_live ;;
  replay) build_replay ;;
  all) build_engine; build_data; build_sound; build_site battle; build_play_data; build_site play; build_duel_data; build_site duel ;;
  *) echo "usage: $0 [engine|data|sound|site|play|duel|share|trailer|live|replay|all]" >&2; exit 2 ;;
esac
