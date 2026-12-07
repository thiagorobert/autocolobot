#!/bin/sh

set -e

LATEST_POUNCH=${1:-`docker images | awk '{ print $1; }' | grep pounch | head -1`}

# check if there is a latest pounch

echo "Running latest gui: $LATEST_POUNCH"

#docker run --net host -p 8080:8080 -p 8081:8081 -p 8082:8082 -ti --rm --entrypoint /bin/bash $LATEST_POUNCH
docker run --net host -p 8080:8080 -p 8081:8081 -p 8082:8082 -ti --rm -e DISPLAY=$DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix --device /dev/snd --entrypoint /bin/bash $LATEST_POUNCH
