cd /home/user/drac; . ./env.sh; s=$1; rm -f w/k_*.pkl; i=0
for g in "face arm" "side foot" "chest hand" "thigh back"; do i=$((i+1)); OMP_NUM_THREADS=1 timeout 170 python3 close.py $s w/k_$i $g > w/k_$i.log 2>&1 & done; wait; grep -h Error w/k_*.log | sort -u
python3 -c "
import pickle,numpy as np; from PIL import Image
I={}
for i,g in enumerate(('face arm','side foot','chest hand','thigh back')):
    for n,a in zip(g.split(),pickle.load(open(f'w/k_{i+1}.pkl','rb'))): I[n]=a
o='face side chest arm hand foot thigh back'.split(); Image.fromarray(np.vstack([np.hstack([I[k] for k in o[j:j+4]]) for j in(0,4)])).save('w/c_$s.jpg',quality=92)"
