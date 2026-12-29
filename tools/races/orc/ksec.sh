for x in m f; do SEX=$x python3 keel.py $( [ $x = m ] && echo m0 m1 m2 m3 || echo f0 f1 f2 f3 f4 ); SEX=$x python3 - <<'E'
import numpy as np,lab as L,ref,os
from PIL import Image
J=[];N=['m0','m1','m2','m3'] if os.environ['SEX']=='m' else ['f0','f1','f4']
for n in N:
    for t in(f'face_{n}.npy',f'/tmp/k_{n}.npy'):
        P=np.load(t); q,_=L.pose(P,ref.turns(P)); q=q[:L.S]; J.append(dict(p=q,view=(20,25),out=f'/tmp/c/{len(J)}.png',centre=(0,q[:,2].max()-.13 if 0 else .62),scale=1300,size=(400,400),sub=1))
        top=q[abs(q[:,0])<.03]; J[-1]['centre']=(0,q[:,2].max()*.906-.07)
L.clay(J); o=Image.new('RGB',(400*len(J)//2,800),'grey')
for i in range(len(J)): m=Image.open(f'/tmp/c/{i}.png').convert('RGBA'); o.paste(m,(i//2*400,i%2*400),m)
o.save(f'/tmp/k{os.environ["SEX"]}.png')
E
done
