#!/bin/bash
# In-engine screenshots of the duel's objects (the native game on a PRIVATE Xvfb, never :0).
#   showcase.sh <overlay dir | -> <out dir> [view ...]
# <overlay dir>: a tree with models/*.mod and/or textures/... that replaces the stock files (it is copied
#   into the run's save dir, which the engine searches before the data dir). "-" = stock data.
# Views: the scenes in showcase/*.txt (robots, base, far). One short game per view; PNG = <out>/<view>.png.
# Env: BIN (native colobot), DATA (a private copy of the installed data dir), XVFB, RES (1920x1080), WAIT_S (12).
# Stock game mode (no --autocolobot), own data + save dirs, private HOME (a user colobot.ini with Setup/VSync
# loops forever on Xvfb). Takes the machine-wide game lock for each short run so harness games are not disturbed.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
OVERLAY=${1:?overlay dir or -}; OUT=${2:?out dir}; shift 2
VIEWS=("$@"); [ ${#VIEWS[@]} -gt 0 ] || VIEWS=(robots base far)
RT=${RT:-/workspace/autocolobot-runtime}
BIN=${BIN:-$RT/install/games/colobot}
B=${B:-/workspace/autocolobot-gfx-build/models}
DATA=${DATA:-$B/data}
XVFB=${XVFB:-$RT/tools/xvfb/root/usr/bin/Xvfb}
DISP=${DISP:-:94}
RES=${RES:-3840x2160}   # the PNGs: robots = the centre half (1920x1080), base/far downscaled to 1920x1080
[ "$DISP" = ":0" ] && { echo "refusing :0" >&2; exit 2; }
export HOME=$B/xhome
SAVE=$B/xsave
mkdir -p "$OUT" "$HOME"
"$XVFB" "$DISP" -screen 0 ${RES}x24 -nolisten tcp > "$OUT/xvfb.log" 2>&1 &
xpid=$!
trap 'kill $xpid 2>/dev/null' EXIT
sleep 2
kill -0 $xpid 2>/dev/null || { echo "Xvfb failed"; cat "$OUT/xvfb.log"; exit 1; }
n=0
for v in "${VIEWS[@]}"; do
  n=$((n + 1))
  lvl=$DATA/levels/battles/chapter009/level00$n
  mkdir -p "$lvl"
  cp "$HERE/showcase/$v.txt" "$lvl/scene.txt"
  echo 'Title.E text="gfx showcase" resume="gfx showcase"' > "$DATA/levels/battles/chapter009/chaptertitle.txt"
  rm -rf "$SAVE" "$HOME/.local/share/colobot"; mkdir -p "$SAVE"
  [ "$OVERLAY" = "-" ] || cp -a "$OVERLAY/." "$SAVE/"
  (
    flock -w 300 9 || echo "no game lock after 300 s; running anyway" >&2
    DISPLAY=$DISP timeout 90 nice -n 10 "$BIN" --datadir "$DATA" --savedir "$SAVE" --loglevel ${LOGLEVEL:-info} \
      --resolution "$RES" ${GFX:+-graphics $GFX} --runscene battles90$n 2> "$OUT/$v.log" &
    gpid=$!
    sleep ${WAIT_S:-14}
    # park the pointer in a corner: at the centre it highlights whatever object is under it
    python3 -c "import ctypes,sys; x=ctypes.CDLL('libX11.so.6'); x.XOpenDisplay.restype=ctypes.c_void_p; d=x.XOpenDisplay(sys.argv[1].encode()); x.XWarpPointer(ctypes.c_void_p(d),0,x.XDefaultRootWindow(ctypes.c_void_p(d)),0,0,0,0,960,2); x.XFlush(ctypes.c_void_p(d)); x.XCloseDisplay(ctypes.c_void_p(d))" "$DISP" 2>/dev/null
    sleep 2
    DISPLAY=$DISP import -window root "$OUT/$v.png"
    # the free camera flies 40 m up, so the close-up is the centre of a 4K frame
    case $v in base|far) convert "$OUT/$v.png" -resize 50% "$OUT/$v.png";; esac
    case $v in *zoom*|robots) convert "$OUT/$v.png" -gravity center -crop 50%x50%+0+0 +repage "$OUT/$v.png";; esac
    kill $gpid 2>/dev/null; wait $gpid 2>/dev/null
  ) 9> "${COLOBOT_LOCK:-/tmp/autocolobot-colobot.lock}"
  grep -ai "error\|couldn't\|failed" "$OUT/$v.log" | grep -vi "vsync\|sound\|music\|audio" | head -5
  echo "$v: $OUT/$v.png"
done
