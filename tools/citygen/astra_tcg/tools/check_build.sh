#!/bin/bash
set -eu
mkdir -p build/clang/tiles
make -f code/Makefile -j1
build/tests >build/testlog
build/city all 2>build/timings
sed -e 's@build/@build/clang/@g' -e 's@../../reference/repo@../../../reference/repo@g' code/Makefile >build/clang/Makefile
make -f build/clang/Makefile -j1 CXX=clang++
build/clang/tests >build/clang/testlog
(
 cd build/clang
 ln -sfn ../../data data
 ./city all 2>timings
 for p in tiles/??.json; do
  cmp "$p" "../../$p"
  echo "$p identical"
 done >byte_checks
)
python tools/export.py >build/usage.log
python - <<'CHECK' >build/clang/layers
import json, subprocess
from pathlib import Path
for tile in sorted(Path('tiles').glob('??.json')):
    drawing = subprocess.check_output(['build/clang/city','drawing',tile.stem])
    assert json.loads(drawing) == json.loads(tile.with_suffix('.layers.json').read_bytes()), tile
    print(tile.stem, 'matched')
CHECK
python tools/accept.py --data-only
