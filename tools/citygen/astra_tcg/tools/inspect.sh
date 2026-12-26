#!/bin/bash
set -eu
for view in "$@";do
 case "$view" in
   green|crown|works|bridge)
    if [ ! -s "inspection/${view}_dusk.png" ] || [ ! -s "inspection/${view}_day.png" ] || [ ! -s "inspection/${view}_soft.png" ];then
     blender -b -t 4 --python-exit-code 1 -P tools/render.py -- "$view" three 720 4 "inspection/$view" >"build/inspect_$view.log" 2>&1
    fi;;
   *)
    if [ ! -s "inspection/${view}.png" ]; then
     light=day
     if [ "$view" = rib ];then light=soft;fi
     tools/run "$view" "$light" 1600 7 "inspection/$view"
    fi;;
 esac
done
