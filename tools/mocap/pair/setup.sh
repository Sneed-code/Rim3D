#!/bin/sh
# Everything the pair tools need, into PAIR_WORK (default /root/work/pair): the rule from the sim's own source, MakeHuman's
# CC0 bodies and clothes (from Ubuntu's archive), a sofa and two surfaces from Poly Haven (CC0). Needs g++, curl, python3 with
# numpy, and a `blender` command (or pip bpy) for extract.py and film.py.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)
WORK=${PAIR_WORK:-/root/work/pair}
SIM=$REPO/game/Plugins/ColonySim/Source/ColonySim
mkdir -p "$WORK/mh" "$WORK/ph/textures" "$WORK/clips"
g++ -std=c++20 -O2 -shared -fPIC -I"$SIM/Public" "$SIM/Private/PairFit.cpp" "$SIM/Private/ArmPose.cpp" "$HERE/api.cpp" -o "$WORK/pf.so"
[ "$1" = rule ] && exit 0
if [ ! -d "$WORK/mh/usr" ]; then
    curl -sfL -o "$WORK/mh.deb" http://archive.ubuntu.com/ubuntu/pool/universe/m/makehuman/makehuman-data_1.1.1-1_all.deb
    dpkg-deb -x "$WORK/mh.deb" "$WORK/mh"
    rm "$WORK/mh.deb"
fi
PH=https://dl.polyhaven.org/file/ph-assets
curl -sfL -o "$WORK/ph/sofa.gltf" $PH/Models/gltf/1k/sofa_02/sofa_02_1k.gltf
curl -sfL -o "$WORK/ph/sofa_02.bin" $PH/Models/gltf/4k/sofa_02/sofa_02.bin
for t in diff arm nor_gl; do
    curl -sfL -o "$WORK/ph/textures/sofa_02_${t}_1k.jpg" $PH/Models/jpg/1k/sofa_02/sofa_02_${t}_1k.jpg
done
for n in wood_floor_deck plastered_wall_02; do
    curl -sfL -o "$WORK/ph/$n.jpg" $PH/Textures/jpg/1k/$n/${n}_diff_1k.jpg
done
