#!/bin/bash
set -eu
for view in C4 B3 C3 city C3_street B3_street market C4_street; do
  if [ -f inspection/${view}_dusk.png ]; then continue; fi
  blender -b -P tools/render.py -- "$view" three 640 3 "inspection/$view" >"inspection/$view.log" 2>&1
done
if [ ! -s inspection/stall.png ];then tools/run stall night 1600 6 inspection/stall;fi
if [ ! -s inspection/close.png ];then tools/run close soft 1600 4 inspection/close;fi
