#!/bin/bash
set -eu
for job in "$@"; do
 [ ! -s "previews/$job.png" ] || continue
 view=${job%_*}
 case "$job" in
   *_day) light=day;samples=6;;
   *_night) light=night;samples=7;;
   city|survey) light=dusk;samples=9;;
   green) light=day;samples=14;;
   crown) light=dusk;samples=12;;
   works) light=dusk;samples=16;;
 esac
 tools/run "$view" "$light" 1600 "$samples" "previews/$job"
done
