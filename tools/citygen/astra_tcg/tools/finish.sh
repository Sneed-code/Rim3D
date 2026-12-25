#!/bin/bash
set -eu
# Build history is preserved in passes and the named B draft.
if [ ! -s build/cityB.png ];then
  tools/run city dusk 870 4 build/cityB
  python tools/pairs.py B
fi
bash tools/inspect.sh works rack
bash tools/final.sh C3_day C3_night C4_day C4_night survey green crown works works_night city
