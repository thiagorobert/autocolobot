#!/bin/sh

set -e

rm -f colobot/CMakeCache.txt
if [ -d "runfiles" ]; then
  cp runfiles/* ../autocolobot_data/ml_out/
  rm -rf runfiles
fi
rm -rf ssb-browser-demo/build/ ssb-browser-demo/dist/
docker build . -t pounch-v`date +"%Y%m%d%H%M%S"`
