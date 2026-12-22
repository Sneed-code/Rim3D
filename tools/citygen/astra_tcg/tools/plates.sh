#!/bin/bash
# Run from out after cache verification. Every full-size plate resumes independently.
set -eu
mkdir -p previews inspection passes
blender -b -t 4 --python-exit-code 1 -P tools/inspect_cell.py -- C >build/cell_inspect.log 2>&1
bash tools/inspect.sh green crown flora rib tray works rack
bash tools/final.sh B3_day B3_night C3_day C3_night C4_day C4_night city survey green crown works works_night
python tools/pairs.py final
