for x in "$@"; do blender -b --python furrend.py -- $x.json 2>&1 | grep -iE "error[^ ]*:|line |killed" ; done
