#!/bin/bash
# rr.sh name cols view...   renders the views in two processes and sheets them
n=$1; c=$2; blender -b --python rend.py -- $n.json 2>&1 | grep -iE "error|line"; shift 2; f=(); for v in "$@"; do f+=(${n}_$v.png); done; python3 sheet.py $n.jpg $c "${f[@]}"
