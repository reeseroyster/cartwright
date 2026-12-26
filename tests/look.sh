#!/bin/bash
# Photographs the window without a display: tests/look.sh out.png "browse=snes-super-metroid" [1360x850] [wait ms]
# Its settings and library live in $LOOK_HOME, never in the user's own.
home=${LOOK_HOME:-/tmp/cartwright-look}
mkdir -p "$home/Downloads"
cd "$(dirname "$0")/.."
HOME=$home XDG_CONFIG_HOME=$home/config XDG_DATA_HOME=$home/data XDG_CACHE_HOME=$home/cache QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 \
  CARTWRIGHT_SHOT=$1 CARTWRIGHT_LOOK=$2 CARTWRIGHT_SIZE=${3:-1360x850} CARTWRIGHT_WAIT=${4:-2500} timeout 90 build/cartwright
