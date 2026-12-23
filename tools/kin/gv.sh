# kin coat sex(CreatorX) views
cd /home/user/kin; KIN_KEEP=/home/user/kin/gp/f.blend blender -b --python-exit-code 3 --python /home/user/rim3d/tools/kin/build_parts.py -- /mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/$3/$3.fbx out gp $1 2>&1 | grep -E "^kin:|Error|File"
python3 gameview.py $1 $2 $3 && blender -b --python-exit-code 3 --python gv_blend.py -- $1 $3 gp/$1_$2 ${5:-0} $4 2>&1 | grep -E "Error:|line |locks under"
