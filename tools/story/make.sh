#!/bin/bash
# Shape, paint and export the ship's core (docs/design/scenes.md), about 6 minutes, in the cloud:
#   tools/story/make.sh <out folder> <folder with the ambientCG 2K scans>
# Then copy <out>/ShipCore, ShipCoreEmpty and ShipCoreParts to Rim3D_Codex on the PC; the codex art steps do the rest.
# (The unused gynoid: "ordo:cabinet()" 3, "ordo:figure()" 1, then export.py, with MAKEHUMAN set, see human.py.)
set -e
cd "$(dirname "$0")"
export PYTHONPATH="$PWD" PYTHONHASHSEED=0
python3 ../lab_grave/make.py -- "core:housing()" "$1/painted" "$2" 4096 3
python3 ../lab_grave/make.py -- "core:parts()" "$1/painted" "$2" 4096 1
python3 core_export.py -- "$1"
