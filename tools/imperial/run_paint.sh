#!/bin/bash
# Paints the janissary's sets and weapons, two at a time. Usage: run_paint.sh <work folder> [piece ...]
W=$1; shift; D=$(dirname "$(readlink -f "$0")"); cd "$D"
one() {
  case $1 in
    Cataphract_helmet?*) IMP_SUIT=Cataphract IMP_SET=helmet IMP_HEAD=${1#Cataphract_helmet} blender -b --factory-startup -P paint.py -- legion $W/out/$1 $W/tex 2048 ;;
    Guard_*|Cataphract_*|Breaker_*|Trooper_*|Assault_*|Gunner_*) IMP_SUIT=${1%%_*} IMP_SET=${1#*_} blender -b --factory-startup -P paint.py -- legion $W/out/$1 $W/tex $([[ $1 = *_cloth ]] && echo 2048 || echo 4096) ;;
    helmet|armour) IMP_SET=$1 IMP_CLOTH=$W/cloth blender -b --factory-startup -P paint.py -- janissary $W/out/$1 $W/tex $([ $1 = armour ] && echo 4096 || echo 2048) ;;
    CoilRifle|PlasmaGun|Pistol|PowerSword|TowerShield|Hammer) IMP_PIECE=$1 blender -b --factory-startup -P paint.py -- elite_arms $W/out/$1 $W/tex 2048 ;;
    MachineGun|Shotgun|Cleaver) IMP_PIECE=$1 blender -b --factory-startup -P paint.py -- janissary_arms $W/out/$1 $W/tex 2048 ;;
    Carbine|Saber|SaberScabbard|RotaryCannon) IMP_PIECE=$1 blender -b --factory-startup -P paint.py -- arsenal $W/out/$1 $W/tex 2048 ;;
    *) IMP_PIECE=$1 blender -b --factory-startup -P paint.py -- $([ $1 = warden ] && echo warden || echo ${IMP_MODULE:-weapons}) $W/out/$1 $W/tex $([ $1 = warden ] && echo 4096 || echo 2048) ;;
  esac > $W/p_$1.log 2>&1
  grep -hE "tris|texel|done|Error" $W/p_$1.log | sed "s/^/$1 /"
}
export -f one; export W
printf '%s\n' "${@:-armour helmet LongRifle Kilij Scabbard}" | tr ' ' '\n' | xargs -P ${JOBS:-2} -I{} bash -c 'one {}'
