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
python tools/accept.py --data-only
