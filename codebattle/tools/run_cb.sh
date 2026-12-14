#!/usr/bin/env bash
# Run N code-battle games of one variant, one at a time, and score each (tools/cbresult.py).
#
#   run_cb.sh <stock-A1|stock-B1|quick-A1|quick-B1> <N> [timeout_s=900]
#
# Same guardrails as autocolobot's run_volcano.sh (AGENT.md): machine-wide flock + no other colobot
# before every game, nice -n 10, timeout, headless at --resolution 1368x768; UI=1 = FULLSCREEN at the
# display's current (native) mode, read from xrandr, with the mode re-checked and restored afterwards.
# The battle lives in its own --savedir ($CB_SAVEDIR, default $RT/codebattle/save; see install_cb.sh),
# so the shared datadir and the user-dir volcano save are untouched; it is re-installed before every game.
# Env: UI=1 (show it), AUTOCAM=1 (engine aerial camera; built for the volcano, untested here - the
# referee's camerafocus director is the default camera), WAIT=<s> (queue behind another game),
# COLOBOT_LOCK, LOGS_ROOT. Logs: $LOGS_ROOT/codebattle/<variant>[-cam][-ui][-watch]-<stamp>.log (+ .time). Never commit.
# WATCH=1 (12-11, for UI=1 viewing): real time, i.e. game speed 1 (COLOBOT_SPEED=1; autocolobot mode runs at speed 4).
# The fixed simulation step (5/1024 game-s) stays the same: speed only sets how many steps run per real second, so the
# simulation is the same (12-11, COLOBOT_DETTRACE, every step: headless speed 1 at 60 frames/s = speed 4; UI on a private
# Xvfb speed 1 = speed 4, 13,002 steps; README 4l). The default timeout becomes 3600 s real. NB before engine branch
# ac/20261212-particle-rng a UI game is not the same game as a headless one with the same seed (README 4l; the same UI game
# on any display, so pick seeds to watch from a UI run); on it, it is the same game (README 4l, "Fixed in the engine").
# The other run switches (FODELAY, LOF, AIM, IPF, WRECK, BTLOG, SLOPE, HEIST, THTARGET) go to install_cb.sh through the
# environment. Variants: <stock|quick>-<A1|B1> (Blitz vs Hawk) and (12-12) -<CA|AC|CB|BC> (Thieves = C vs Blitz = A / Hawk = B;
# the first letter plays team 1, south).
set -u
VARIANT=${1:?variant}; N=${2:?N}; TMO=${3:-900}
if [ "${WATCH:-0}" = 1 ]; then
  [ -z "${3:-}" ] && TMO=3600
  export COLOBOT_SPEED=1
fi
HERE=$(cd "$(dirname "$0")" && pwd)
RT=${RT:-/workspace/autocolobot-runtime}
COLOBOT_INSTALL=${COLOBOT_INSTALL:-$RT/install}
DATADIR=$COLOBOT_INSTALL/share/games/colobot
LOGS_ROOT=${LOGS_ROOT:-$RT/logs}
SAVEDIR=${CB_SAVEDIR:-$RT/codebattle/save}
mkdir -p "$LOGS_ROOT/codebattle"

LOCK=${COLOBOT_LOCK:-/tmp/autocolobot-colobot.lock}
exec 9>>"$LOCK"
if ! flock -w "${WAIT:-0}" 9; then echo "another batch holds $LOCK; refusing" >&2; exit 3; fi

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

if [ "${UI:-0}" = 1 ]; then
  UIRES=$(xrandr --current 2>/dev/null | awk '$2 ~ /\*/ {print $1; exit}')
  [[ "$UIRES" =~ ^[0-9]+x[0-9]+$ ]] || { echo "UI=1: can't read the current mode of DISPLAY=${DISPLAY:-unset}; refusing" >&2; exit 1; }
  echo "UI=1: fullscreen at the display's current mode $UIRES (DISPLAY=$DISPLAY)"
fi

for i in $(seq 1 "$N"); do
  if [ -e "$LOGS_ROOT/codebattle/STOP" ]; then echo "STOP file found, ending batch"; rm -f "$LOGS_ROOT/codebattle/STOP"; break; fi
  load=$(cut -d' ' -f1 /proc/loadavg)
  while awk "BEGIN{exit !($load > 8)}"; do echo "load $load > 8, pausing 60 s"; sleep 60; load=$(cut -d' ' -f1 /proc/loadavg); done
  require_no_colobot
  CB_SAVEDIR=$SAVEDIR "$HERE/install_cb.sh" "$VARIANT" >/dev/null || exit 1
  stamp=$(date +%Y%m%d%H%M%S)
  tag=""; [ "${AUTOCAM:-0}" = 1 ] && tag="$tag-cam"; [ "${UI:-0}" = 1 ] && tag="$tag-ui"; [ "${WATCH:-0}" = 1 ] && tag="$tag-watch"
  log=$LOGS_ROOT/codebattle/$VARIANT$tag-$stamp.log
  echo "[$(date +%T)] $VARIANT game $i/$N -> $log"
  start=$(date +%s.%N)
  if [ "${UI:-0}" = 1 ]; then mode=(--resolution "$UIRES"); else mode=(--resolution 1368x768 -headless); fi
  # COLOBOT_AUTOCOLOBOT=1: autocolobot mode (--runscene loads the battle save, quit at the end); without it
  # the engine (since 2026-12-09) plays the stock game. Older binaries ignore it.
  COLOBOT_AUTOCOLOBOT=1 COLOBOT_AUTOCAM=${AUTOCAM:-0} COLOBOT_AUTOCAM_INTRO=${INTRO:-0} \
  timeout "$TMO" nice -n 10 "$COLOBOT_INSTALL/games/colobot" --datadir "$DATADIR" --savedir "$SAVEDIR" \
    --loglevel info --runscene missions303 "${mode[@]}" 2> "$log" &
  tpid=$!
  foreign=$(mktemp)
  ( while kill -0 "$tpid" 2>/dev/null; do
      for p in $(pgrep -x colobot); do
        [ "$(ps -o ppid= -p "$p" 2>/dev/null | tr -d ' ')" = "$tpid" ] || echo "$p"
      done >> "$foreign"
      sleep 5
    done ) 9>&- &
  wpid=$!
  wait "$tpid"; rc=$?
  pkill -PIPE -P "$wpid" 2>/dev/null; kill -PIPE "$wpid" 2>/dev/null; wait "$wpid" 2>/dev/null
  pgrep -x colobot >> "$foreign"
  secs=$(echo "$(date +%s.%N) - $start" | bc)
  if [ $rc -eq 124 ]; then echo "TIMEDOUT: $secs seconds" >> "$log"; else echo "DONE: $secs seconds" >> "$log"; fi
  if [ -s "$foreign" ]; then
    others=$(sort -un "$foreign" | tr '\n' ' ')
    echo "CONCURRENT: pid $others" >> "$log"
    echo "[$(date +%T)] WARNING: another colobot (pid $others) ran during this game; exclude it" >&2
  fi
  rm -f "$foreign"
  if [ "${UI:-0}" = 1 ]; then
    now=$(xrandr --current 2>/dev/null | awk '$2 ~ /\*/ {print $1; exit}')
    if [ "$now" != "$UIRES" ]; then
      out=$(xrandr --current | awk '/ connected primary/ {print $1; exit}')
      echo "[$(date +%T)] WARNING: display mode is ${now:-unknown}, not $UIRES; restoring: xrandr --output ${out:-HDMI-0} --auto" >&2
      echo "DISPLAYMODE: changed to ${now:-unknown} (was $UIRES); restored with xrandr --output ${out:-HDMI-0} --auto" >> "$log"
      xrandr --output "${out:-HDMI-0}" --auto
    fi
  fi
  echo "$secs" > "${log%.log}.time"
  python3 -I "$HERE/cbresult.py" "$log"
done
