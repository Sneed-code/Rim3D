#!/bin/bash
set -eu
mkdir -p inspection build/C
for view in city B3_street market B3 C3 C4 C3_street C4_street; do
  if [ ! -s "inspection/${view}_dusk.png" ]; then
    blender -b -t 4 --python-exit-code 1 -P tools/render.py -- "$view" three 512 3 "inspection/$view" >"inspection/$view.log" 2>&1
    test -s "inspection/${view}_dusk.png"
  fi
  if [ "$view" = market ] && [ ! -e compare_C.png ];then
    for pair in city:city B3_street:core market:market; do
      cp "inspection/${pair%:*}_dusk.png" "build/C/${pair#*:}.png"
    done
    python tools/compare.py C
  fi
done
if [ ! -s inspection/stall.png ];then tools/run stall night 1600 8 inspection/stall;fi
if [ ! -s inspection/close.png ];then tools/run close soft 1600 7 inspection/close;fi
