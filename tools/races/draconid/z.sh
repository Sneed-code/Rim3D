# z.sh sex "spots" "spots": quick look at chosen spots
cd /home/user/drac; . ./env.sh; export OMP_NUM_THREADS=1; s=$1; shift; rm -f w/z?.pkl; i=0; for g in "$@"; do i=$((i+1)); python3 close.py $s w/z$i $g >w/z$i.log 2>&1 & done; wait; tail -qn1 w/z?.log
python3 -c "
import pickle,glob,numpy as np;from PIL import Image
I=sum([pickle.load(open(f,'rb')) for f in sorted(glob.glob('w/z?.pkl'))],[]); Image.fromarray(np.hstack(I)).save('w/z.jpg',quality=92)"
