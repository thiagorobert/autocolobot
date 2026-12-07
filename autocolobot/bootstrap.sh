#!/bin/sh

set -e

echo "Colobot installed at $COLOBOT_INSTALL"

#Xvfb :1 -screen 0 1024x768x16 &> xvfb.log  &
#DISPLAY=:1.0
#export DISPLAY

echo "running autocolobot...."
python3 $AUTOCOLOBOT_ROOT/src/auto.py tornament ui 5 2>&1 > ${LOGS_ROOT}/autocolobot.log &

echo "starting a file server...."
cd $AUTOCOLOBOT_ROOT/runlogs/..
#python3 -m http.server 8081 2>&1  > ${LOGS_ROOT}/fileserver.log &
python3 -m http.server 8081 2>&1  > ${LOGS_ROOT}/fileserver.log

echo "starting gotty...."
/go/bin/gotty --port 8082 -w /bin/bash 2>&1  > ${LOGS_ROOT}/gotty.log  &

echo "starting ssb-browser-demo..."
cd /go/src/poun.ch/ssb-browser-demo/dist
#npx http-server --port 8080 --silent
npx http-server --port 8080 | tee ${LOGS_ROOT}/pounch.log
