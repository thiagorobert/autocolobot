#!/bin/sh

set -e

LATEST_POUNCH=${1:-`docker images | awk '{ print $1; }' | grep pounch | head -1`}

# check if there is a latest pounch

echo "Running latest gui: $LATEST_POUNCH"

# on 2021-08-18, colobot stopped working - I fixed it by adding '--net host' below.
#docker run --net host -p 8080:8080 -p 8081:8081 -p 8082:8082 -ti --rm -e DISPLAY=$DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix -v /workspace/autocolobot_data/docker-logs/v3-macmini:/tmp/runlogs --device /dev/snd $LATEST_POUNCH
docker run --net host -p 8080:8080 -p 8081:8081 -p 8082:8082 -ti --rm -e DISPLAY=$DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix --device /dev/snd $LATEST_POUNCH
