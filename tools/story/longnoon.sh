#!/bin/bash
# Marl Longnoon's head, the chip in it and the chip out of it (docs/design/story.md), about 4 minutes, in the cloud:
#   tools/story/longnoon.sh <out> <raw kin folder> <makehuman folder> <ambientCG folder>      (what is in them: longnoon.py)
# Then copy <out>/LongnoonHead, LongnoonSlot and LongnoonChip to Rim3D_Codex on the PC; the codex art steps do the rest.
set -e
H="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$1"
B="blender -b --factory-startup --python-exit-code 3 --python $H"
python3 "$H/longnoon_skin.py" "$1" "$2" "$3"
$B/longnoon.py -- "$1" "$2" "$3" "$4"
$B/longnoon_look.py -- "$1" position
python3 "$H/longnoon_skin.py" "$1" "$2" "$3" marks
$B/longnoon.py -- "$1" "$2" "$3" "$4"
$B/longnoon_look.py -- "$1" "${@:5}"
