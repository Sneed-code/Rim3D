# Pictures of kin exactly as the game draws them: the finished parts mesh (build_parts.py) on the game's own body with its near outline
# (mh_smooth.py), posed by the rules. The only pictures to show anyone; furrend.py's hair-by-hair ones are for shaping.
#   bash preview.sh VIEWS KIN COAT CreatorFemale|CreatorMale [csv first last step] ; WIDTH and SAMPLES from the environment
# VIEWS, with commas: head face front side bust bustl back earf ears earb. Without a csv: at rest. Writes gp_KIN_COAT_SEX/VIEW_FRAME.jpg
set -e
cd /home/user/kin; V=$1; K=$2; C=$3; S=$4; D=gp_${K}_${C}_$S; T=/home/user/rim3d/tools/kin
CSV=${5:-$D/rest.csv}; mkdir -p $D; printf '0,0,0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0,0,0\n' > $D/rest.csv
KIN_KEEP=$PWD/$D/f.blend blender -b --factory-startup --python-exit-code 3 --python $T/build_parts.py -- /mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/$S/$S.fbx out $D $K > $D/build.log 2>&1
sed "s#'gp/#'$D/#g" gameview.py > $D/view.py; PYTHONPATH=$PWD python3 $D/view.py $K $C $S
blender -b --python-exit-code 3 --python tongue_film.py -- $K $S $D $D/f.blend $CSV $V ${6:-0} ${7:-1} ${8:-1} ${WIDTH:-800} ${SAMPLES:-24} > $D/draw.log 2>&1
