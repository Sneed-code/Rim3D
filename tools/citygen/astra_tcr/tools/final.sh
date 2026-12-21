#!/bin/bash
# From the project root after build/city all and tools/cache.py.
set -eu
render(){
 local path="previews/$1"
 if [ ! -s "$path.png" ]; then
  tools/run "$2" "$3" 1600 "$4" "$path"
 fi
}
render city city dusk 7
# The detail plates are reviewed separately from the street views.
if [[ ! -s inspection/stall.png ]]; then
 tools/run stall night 1600 8 inspection/stall
fi
for tile in B3 C3 C4;do
 render "${tile}_day" "$tile" day 6
 render "${tile}_night" "$tile" night 7
done
render B3_street B3_street night 9
render C3_street C3_street dusk 9
render C4_street C4_street night 9
render market market night 10
python tools/compare.py final
python tools/proof.py
