#!/bin/bash
set -eu
folder=build/$1
mkdir -p "$folder"
for args in 'city dusk city' 'B3_street night core' 'market night market' 'C3_street dusk podium'; do
 read -r view lighting name <<< "$args"
 if [ ! -s "$folder/$name.png" ];then tools/run "$view" "$lighting" 640 3 "$folder/$name"; fi
 if [ "$name" = market ];then python tools/compare.py "$1";fi
done
