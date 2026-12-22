#!/bin/bash
# Paints the janissary's sets and weapons, two at a time. Usage: run_paint.sh <work folder> [piece ...]
W=$1; shift; D=$(dirname "$(readlink -f "$0")"); cd "$D"
one() {
  case $1 in
    helmet|armour) IMP_SET=$1 IMP_CLOTH=$W/cloth blender -b --factory-startup -P paint.py -- janissary $W/out/$1 $W/tex $([ $1 = armour ] && echo 4096 || echo 2048) ;;
    *) IMP_PIECE=$1 blender -b --factory-startup -P paint.py -- $([ $1 = warden ] && echo warden || echo ${IMP_MODULE:-weapons}) $W/out/$1 $W/tex $([ $1 = warden ] && echo 4096 || echo 2048) ;;
  esac > $W/p_$1.log 2>&1
  grep -hE "tris|texel|done|Error" $W/p_$1.log | sed "s/^/$1 /"
}
export -f one; export W
printf '%s\n' "${@:-armour helmet LongRifle Kilij Scabbard}" | tr ' ' '\n' | xargs -P 2 -I{} bash -c 'one {}'
