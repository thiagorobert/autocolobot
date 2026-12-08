#!/usr/bin/env bash
# Run N headless Volcano Arena games for one variant, one at a time, and score them.
#
#   run_volcano.sh <variant> <N> [timeout_s]
#
# <variant> is "base" (volcano-arena/{ai,scene} as committed) or a directory name under
# volcano-arena/variants/. A variant dir may hold ai/*.txt, scene/scene.txt and/or
# savegame/data.sav; those files
# are copied over the base ones in the installed datadir (the committed base files are never
# modified, so every variant stays recoverable).
#
# Logs: $LOGS_ROOT/volcano/<variant>-<stamp>.log (+ .time with real seconds). Never commit them.
# Guardrails (AGENT.md): headless, --resolution 1368x768, nice -n 10, one game at a time.
#
# Env switches:
#   AUTOCAM=1  aerial follow-the-battle camera (engine COLOBOT_AUTOCAM=1; logs ACCAM/ACEVT lines)
#   UI=1       show the game in a window on $DISPLAY (--windowed, never fullscreen) instead of -headless
#   INTRO=<s>  autocam intro flyover length in real seconds (default 15; 0 = off). The simulation
#              is frozen while it flies (engine COLOBOT_AUTOCAM_INTRO). Only with AUTOCAM=1.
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

if pgrep -x colobot >/dev/null; then echo "colobot already running; refusing" >&2; exit 1; fi

# --- install the volcano + variant overlay ---
[ -f "$L3/scene_original.txt" ] || cp "$L3/scene.txt" "$L3/scene_original.txt"
cp "$VA/scene/scene.txt" "$L3/scene.txt"
cp "$VA/textures/relief_volcano_big.png" "$DATADIR/textures/"
cp "$VA"/ai/*.txt "$DATADIR/ai/"
if [ "$VARIANT" != base ]; then
  VD=$VA/variants/$VARIANT
  [ -d "$VD" ] || { echo "no variant dir $VD" >&2; exit 1; }
  [ -d "$VD/ai" ] && cp "$VD"/ai/*.txt "$DATADIR/ai/"
  [ -f "$VD/scene/scene.txt" ] && cp "$VD/scene/scene.txt" "$L3/scene.txt"
fi
SAVE=$VA/savegame/data.sav
[ "$VARIANT" != base ] && [ -f "$VA/variants/$VARIANT/savegame/data.sav" ] && SAVE=$VA/variants/$VARIANT/savegame/data.sav
# The user save dir is searched first (reference/engine.md), so the game loads this copy.
cmp -s "$SAVE" "$SAV/data.sav" || cp "$SAVE" "$SAV/data.sav"

for i in $(seq 1 "$N"); do
  # touch $LOGS_ROOT/volcano/STOP to end the batch after the current game (early stop).
  if [ -e "$LOGS_ROOT/volcano/STOP" ]; then echo "STOP file found, ending batch"; rm -f "$LOGS_ROOT/volcano/STOP"; break; fi
  load=$(cut -d' ' -f1 /proc/loadavg)
  while awk "BEGIN{exit !($load > 8)}"; do
    echo "load $load > 8, pausing 60 s"; sleep 60; load=$(cut -d' ' -f1 /proc/loadavg)
  done
  stamp=$(date +%Y%m%d%H%M%S)
  tag=""; [ "${AUTOCAM:-0}" = 1 ] && tag="$tag-cam"; [ "${UI:-0}" = 1 ] && tag="$tag-ui"
  log=$LOGS_ROOT/volcano/$VARIANT$tag-$stamp.log
  echo "[$(date +%T)] $VARIANT game $i/$N -> $log"
  start=$(date +%s.%N)
  if [ "${UI:-0}" = 1 ]; then mode=(--windowed); else mode=(-headless); fi
  COLOBOT_AUTOCAM=${AUTOCAM:-0} COLOBOT_AUTOCAM_INTRO=${INTRO:-15} timeout "$TMO" nice -n 10 "$COLOBOT_INSTALL/games/colobot" --datadir "$DATADIR" --loglevel info \
    --runscene missions303 --resolution 1368x768 "${mode[@]}" 2> "$log"
  rc=$?
  secs=$(echo "$(date +%s.%N) - $start" | bc)
  if [ $rc -eq 124 ]; then echo "TIMEDOUT: $secs seconds" >> "$log"; else echo "DONE: $secs seconds" >> "$log"; fi
  echo "$secs" > "${log%.log}.time"
  python3 "$(dirname "$0")/excite.py" "$log" | head -2
done
