#!/usr/bin/env bash
# Build cbotcheck (offline CBOT compiler) against the colobot source headers and the already
# built libCBot.so. Reads the engine tree, writes only into this directory. No game launch.
#   ./build.sh            -> ./cbotcheck
#   ./cbotcheck ../../ai/*.txt
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${COLOBOT_SRC:-/workspace/autocolobot/autocolobot/colobot/src}
LIBDIR=${CBOT_LIBDIR:-/workspace/autocolobot/autocolobot/colobot/build/src/CBot}
python3 -I "$HERE/gen_inc.py" "$SRC" "$HERE/gen_defs.inc"
g++ -std=c++14 -O0 -w -I"$SRC" -I"$HERE" "$HERE/cbotcheck.cpp" -o "$HERE/cbotcheck" \
    -L"$LIBDIR" -lCBot -Wl,-rpath,"$LIBDIR"
echo "built $HERE/cbotcheck"
