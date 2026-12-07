#!/bin/sh

set -e
SRC=${1:-/logs/runlogs/}
DST=${2:-/tmp/}
STAMP=`date +"%Y%m%d%H%M%S"`
TGZ_FULLPATH=/tmp/logs-$STAMP.tgz
CONTAINER_ID=`docker ps | grep -v IMAGE | awk '{ print $1; }' | head -1`
docker exec -it $CONTAINER_ID /bin/bash -c "tar zcf $TGZ_FULLPATH --directory $SRC ."
docker cp $CONTAINER_ID:$TGZ_FULLPATH $DST
tar zxf $TGZ_FULLPATH --directory /workspace/autocolobot_data/docker-logs/v4-macmini/
rm $TGZ_FULLPATH
docker exec -it $CONTAINER_ID /bin/bash -c "rm $TGZ_FULLPATH"
