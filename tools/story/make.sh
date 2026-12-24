#!/bin/bash
# Shape, paint and export the Ordo Historia (docs/design/scenes.md), about 5 minutes, in the cloud:
#   MAKEHUMAN=<folder, see human.py> tools/story/make.sh <out folder> <folder with the ambientCG 2K scans>
# Then copy <out>/OrdoHistoria and <out>/OrdoHistoriaParts to Rim3D_Codex on the PC; the codex art steps do the rest.
set -e
cd "$(dirname "$0")"
export PYTHONPATH="$PWD" PYTHONHASHSEED=0
python3 ../lab_grave/make.py -- "ordo:cabinet()" "$1" "$2" 4096 3
python3 ../lab_grave/make.py -- "ordo:figure()" "$1" "$2" 4096 1
python3 export.py -- "$1"
