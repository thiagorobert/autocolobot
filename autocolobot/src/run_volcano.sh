#!/usr/bin/env bash
# Run N headless Volcano Arena games for one variant, one at a time, and score them.
#
#   run_volcano.sh <variant> <N> [timeout_s]
#
# <variant> is "base" (volcano-arena/{ai,scene} as committed) or a directory name under
# volcano-arena/variants/. A variant dir may hold ai/*.txt, scene/scene.txt and/or
# savegame/data.sav; those files
# are copied over the base ones in the installed datadir (the committed base files are never
# modified, so every variant stays recoverable). A variant dir may also hold a `parent` file:
# one variant name per line, applied (recursively, in order) before the variant's own files, so
# a variant only stores what it changes. The last savegame/data.sav in that order wins. A variant
# reached twice is applied once, at its first position (so "v6-oc" then "v6-4f-q1", both children
# of v6-all-flyers, give v6-oc's flyer.txt with v6-4f-q1's save).
#
# Logs: $LOGS_ROOT/volcano/<variant>-<stamp>.log (+ .time with real seconds). Never commit them.
# Guardrails (AGENT.md): headless at --resolution 1368x768 (UI=1: fullscreen at the native mode), nice -n 10,
# one game at a time.
#
# Env switches:
#   AUTOCAM=1  aerial follow-the-battle camera (engine COLOBOT_AUTOCAM=1; logs ACCAM/ACEVT lines)
#   UI=1       show the game FULLSCREEN on $DISPLAY at the display's current (native) mode, read from
#              xrandr (2560x1440 on :0), instead of -headless; the mode never changes (human rule
#              2026-12-08). After the game the mode is checked and restored with xrandr --auto if not.
#   INTRO=<s>  autocam intro flyover length in real seconds (default 15; 0 = off). The simulation
#              is frozen while it flies (engine COLOBOT_AUTOCAM_INTRO). Only with AUTOCAM=1.
#   FLYER=0|1  autocam "flyer first" phase after the intro (default 1): follow the escort flyer, then
#              backtrack to the arc behind the tanks (engine COLOBOT_AUTOCAM_FLYER). Only with AUTOCAM=1.
#   FLYER_PROGRESS=<%> / FLYER_COMBAT=<tanks> / FLYER_TIME=<game s> / BACKTRACK=<real s>
#              the flyer -> backtrack trigger, whichever comes first (defaults 70 / 2 / 240; 0 = off)
#              and the backtrack move length (default 6) (engine COLOBOT_AUTOCAM_FLYER_PROGRESS, ...)
#   VEG=0|1|<name>  append the vegetation block volcano-arena/vegetation/<name>.sav to the installed data.sav,
#              after the variant's save. Default OFF (VEG=0) for every variant, UI and headless alike (2026-12-09:
#              vegetation is parked, ~/orchestrator/IDEAS.md #1; before, v5-duo defaulted on). VEG=1 = the chain's
#              `veg` file (v5-duo: veg-full-v1), else veg-full-v1; VEG=<name> = that block.
#              veg-full-v1 (volcano-arena/tools/veg_generate.py --palette full) has solid trees and bushes beside
#              the corridor and on the cone: tanks bump into them (gameplay), so it is part of the scenario.
#   CAM_PITCH=<deg>  autocam elevation above its look-at, for the arc and the flyer phase (default 28; the flyer
#              phase rises above it only when the flyer is steeply above its target) (engine COLOBOT_AUTOCAM_PITCH)
#   WAIT=<s>   if another colobot is running when a game is due, wait up to <s> s for it to end
#              (default 0 = refuse at once). Either way the batch exits with status 3 rather than
#              start a game next to another colobot.
#
# Concurrency guard (one game per machine, so frame time and CPU are never shared):
#   - the batch holds the machine-wide lock $LOCK for its whole life (a second run_volcano.sh
#     waits WAIT s, then refuses, so it can't re-install a different variant between our games);
#   - before EVERY game it refuses (or waits, WAIT=) while any colobot process is running, even
#     one started by another runner or another runtime (run_flyer.sh, auto.py, by hand);
#   - the variant overlay is re-installed before every game;
#   - during the game a watcher samples every 5 s for foreign colobot processes; if it sees one, the
#     log gets a "CONCURRENT: pid ..." line and the batch prints a warning (exclude that game).
set -u
VARIANT=${1:?variant}; N=${2:?N}; TMO=${3:-1200}
ROOT=${ROOT:-/workspace/autocolobot}
RT=${RT:-/workspace/autocolobot-runtime}
COLOBOT_INSTALL=${COLOBOT_INSTALL:-$RT/install}
DATADIR=$COLOBOT_INSTALL/share/games/colobot
LOGS_ROOT=${LOGS_ROOT:-$RT/logs}
VA=$ROOT/volcano-arena
L3=$DATADIR/levels/missions/chapter003/level003
SAV=$HOME/.local/share/colobot/savegame/thiago/saveTropica3
mkdir -p "$LOGS_ROOT/volcano" "$SAV"

LOCK=${COLOBOT_LOCK:-/tmp/autocolobot-colobot.lock}
exec 9>>"$LOCK"
if ! flock -w "${WAIT:-0}" 9; then echo "another batch holds $LOCK; refusing" >&2; exit 3; fi

# Refuse (exit 3) unless no colobot process is running; with WAIT=<s>, wait up to <s> s first.
require_no_colobot() {
  local waited=0 pids
  while pids=$(pgrep -x colobot | tr '\n' ' ') && [ -n "$pids" ]; do
    if [ "$waited" -ge "${WAIT:-0}" ]; then
      echo "[$(date +%T)] colobot already running (pid $pids); refusing to start a game" >&2; exit 3
    fi
    [ "$waited" = 0 ] && echo "[$(date +%T)] colobot running (pid $pids); waiting up to ${WAIT:-0}s"
    sleep 10; waited=$((waited + 10))
  done
}

# --- install the volcano + variant overlay (before every game) ---
# Overlay order: base, then each variant in `parent` files (depth first), then the variant itself.
CHAIN=()
resolve_chain() {   # appends $1's parents (recursively) and then $1 to CHAIN; each variant once
  local v=$1 p c
  for c in "${CHAIN[@]}"; do [ "$c" = "$v" ] && return; done
  [ -d "$VA/variants/$v" ] || { echo "no variant dir $VA/variants/$v" >&2; exit 1; }
  [ ${#CHAIN[@]} -lt 20 ] || { echo "variant parent chain too deep (cycle?) at $v" >&2; exit 1; }
  if [ -f "$VA/variants/$v/parent" ]; then
    while read -r p; do [ -n "$p" ] && resolve_chain "$p"; done < "$VA/variants/$v/parent"
  fi
  CHAIN+=("$v")
}
[ "$VARIANT" = base ] || resolve_chain "$VARIANT"
SAVE=$VA/savegame/data.sav
for v in "${CHAIN[@]}"; do [ -f "$VA/variants/$v/savegame/data.sav" ] && SAVE=$VA/variants/$v/savegame/data.sav; done
[ "$VARIANT" = base ] || echo "overlay: base ${CHAIN[*]} (save: ${SAVE#$VA/})"
# Vegetation: off unless VEG is set (12-09: parked). A variant's `veg` file (last one in the chain wins) names
# the block VEG=1 uses (VEG=1 the chain's block, else veg-full-v1; VEG=<name> that block; VEG=0 off).
VEGDEF=0
for v in "${CHAIN[@]}"; do [ -f "$VA/variants/$v/veg" ] && VEGDEF=$(tr -d ' \n' < "$VA/variants/$v/veg"); done
VEG=${VEG:-0}; VEGF=""   # Original (12-08): VEG=${VEG:-$VEGDEF}, i.e. v5-duo on by default
if [ "$VEG" != 0 ]; then
  [ "$VEG" = 1 ] && { [ "$VEGDEF" != 0 ] && VEG=$VEGDEF || VEG=veg-full-v1; }
  VEGF=$VA/vegetation/$VEG.sav
  [ -f "$VEGF" ] || { echo "no vegetation block $VEGF" >&2; exit 1; }
  # ids must not collide with the save's (the block uses 20000+)
  dup=$(grep -ho ' id=[0-9]*' "$SAVE" "$VEGF" | sort | uniq -d | head -3)
  [ -z "$dup" ] || { echo "VEG: duplicate ids between $SAVE and $VEGF: $dup" >&2; exit 1; }
  echo "vegetation: ${VEGF#$VA/} ($(grep -c '^CreateObject' "$VEGF") objects)"
fi
install_overlay() {
  [ -f "$L3/scene_original.txt" ] || cp "$L3/scene.txt" "$L3/scene_original.txt"
  cp "$VA/scene/scene.txt" "$L3/scene.txt"
  cp "$VA/textures/relief_volcano_big.png" "$DATADIR/textures/"
  cp "$VA"/ai/*.txt "$DATADIR/ai/"
  local v VD
  for v in "${CHAIN[@]}"; do
    VD=$VA/variants/$v
    [ -d "$VD/ai" ] && cp "$VD"/ai/*.txt "$DATADIR/ai/"
    [ -f "$VD/scene/scene.txt" ] && cp "$VD/scene/scene.txt" "$L3/scene.txt"
  done
  # The user save dir is searched first (reference/engine.md), so the game loads this copy.
  if [ -n "$VEGF" ]; then
    { cat "$SAVE"; echo; cat "$VEGF"; } > "$SAV/data.sav.tmp" && mv "$SAV/data.sav.tmp" "$SAV/data.sav"
  else
    cmp -s "$SAVE" "$SAV/data.sav" || cp "$SAVE" "$SAV/data.sav"
  fi
}

require_no_colobot
install_overlay

# UI=1: fullscreen at the display's current mode (the starred xrandr mode, e.g. 2560x1440 on :0).
if [ "${UI:-0}" = 1 ]; then
  UIRES=$(xrandr --current 2>/dev/null | awk '$2 ~ /\*/ {print $1; exit}')
  [[ "$UIRES" =~ ^[0-9]+x[0-9]+$ ]] || { echo "UI=1: can't read the current mode of DISPLAY=${DISPLAY:-unset} from xrandr; refusing (a wrong --resolution would change the display mode)" >&2; exit 1; }
  echo "UI=1: fullscreen at the display's current mode $UIRES (DISPLAY=$DISPLAY)"
fi

for i in $(seq 1 "$N"); do
  # touch $LOGS_ROOT/volcano/STOP to end the batch after the current game (early stop).
  if [ -e "$LOGS_ROOT/volcano/STOP" ]; then echo "STOP file found, ending batch"; rm -f "$LOGS_ROOT/volcano/STOP"; break; fi
  load=$(cut -d' ' -f1 /proc/loadavg)
  while awk "BEGIN{exit !($load > 8)}"; do
    echo "load $load > 8, pausing 60 s"; sleep 60; load=$(cut -d' ' -f1 /proc/loadavg)
  done
  require_no_colobot
  install_overlay
  stamp=$(date +%Y%m%d%H%M%S)
  tag=""; [ "${AUTOCAM:-0}" = 1 ] && tag="$tag-cam"; [ "${UI:-0}" = 1 ] && tag="$tag-ui"; [ -n "$VEGF" ] && tag="$tag-veg"
  log=$LOGS_ROOT/volcano/$VARIANT$tag-$stamp.log
  echo "[$(date +%T)] $VARIANT game $i/$N -> $log"
  start=$(date +%s.%N)
  # UI games are always fullscreen at the display's current (native) mode, so the mode never
  # changes (human rule, 2026-12-08). No --windowed: the patched app.cpp then forces fullscreen.
  if [ "${UI:-0}" = 1 ]; then mode=(--resolution "$UIRES"); else mode=(--resolution 1368x768 -headless); fi
  # COLOBOT_AUTOCOLOBOT=1: autocolobot mode (the volcano save, the autonomous battle, quit at the end);
  # without it the engine (since 2026-12-09) plays the stock game. Older binaries ignore it.
  COLOBOT_AUTOCOLOBOT=1 \
  COLOBOT_AUTOCAM=${AUTOCAM:-0} COLOBOT_AUTOCAM_INTRO=${INTRO:-15} COLOBOT_AUTOCAM_FLYER=${FLYER:-1} \
  COLOBOT_AUTOCAM_FLYER_PROGRESS=${FLYER_PROGRESS:-70} COLOBOT_AUTOCAM_FLYER_COMBAT=${FLYER_COMBAT:-2} \
  COLOBOT_AUTOCAM_FLYER_TIME=${FLYER_TIME:-240} COLOBOT_AUTOCAM_BACKTRACK=${BACKTRACK:-6} \
  COLOBOT_AUTOCAM_PITCH=${CAM_PITCH:-28} \
  timeout "$TMO" nice -n 10 "$COLOBOT_INSTALL/games/colobot" --datadir "$DATADIR" --loglevel info \
    --runscene missions303 "${mode[@]}" 2> "$log" &
  tpid=$!   # timeout's pid; nice execs into colobot, so our colobot's parent is $tpid
  foreign=$(mktemp)
  ( while kill -0 "$tpid" 2>/dev/null; do
      for p in $(pgrep -x colobot); do
        [ "$(ps -o ppid= -p "$p" 2>/dev/null | tr -d ' ')" = "$tpid" ] || echo "$p"
      done >> "$foreign"
      sleep 5
    done ) 9>&- &   # the watcher (and its sleep) must not hold the lock after we exit
  wpid=$!
  wait "$tpid"; rc=$?
  pkill -PIPE -P "$wpid" 2>/dev/null; kill -PIPE "$wpid" 2>/dev/null; wait "$wpid" 2>/dev/null   # SIGPIPE: bash prints no "Terminated"
  pgrep -x colobot >> "$foreign"   # final sample: ours has exited, so any colobot now is foreign
  secs=$(echo "$(date +%s.%N) - $start" | bc)
  if [ $rc -eq 124 ]; then echo "TIMEDOUT: $secs seconds" >> "$log"; else echo "DONE: $secs seconds" >> "$log"; fi
  if [ -s "$foreign" ]; then
    others=$(sort -un "$foreign" | tr '\n' ' ')
    echo "CONCURRENT: pid $others" >> "$log"
    echo "[$(date +%T)] WARNING: another colobot (pid $others) ran during this game; exclude it" >&2
  fi
  rm -f "$foreign"
  if [ "${UI:-0}" = 1 ]; then   # the display mode must be unchanged; restore it if the game switched it
    now=$(xrandr --current 2>/dev/null | awk '$2 ~ /\*/ {print $1; exit}')
    if [ "$now" != "$UIRES" ]; then
      out=$(xrandr --current | awk '/ connected primary/ {print $1; exit}')
      echo "[$(date +%T)] WARNING: display mode is ${now:-unknown}, not $UIRES; restoring: xrandr --output ${out:-HDMI-0} --auto" >&2
      echo "DISPLAYMODE: changed to ${now:-unknown} (was $UIRES); restored with xrandr --output ${out:-HDMI-0} --auto" >> "$log"
      xrandr --output "${out:-HDMI-0}" --auto
    fi
  fi
  echo "$secs" > "${log%.log}.time"
  python3 "$(dirname "$0")/excite.py" "$log" | head -2
done
