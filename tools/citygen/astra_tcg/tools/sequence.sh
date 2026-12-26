#!/bin/bash
set -eu
for view in "$@"; do
 case "$view" in
  wa) tools/run works dusk 720 4 build/worksB;;
  ca) tools/run city dusk 870 4 build/cityB;;
  lights) bash tools/inspect.sh works;;
  rack|tray|flora|rib) bash tools/inspect.sh "$view";;
  *) bash tools/final.sh "$view";;
 esac
done
