"the five bald in clay, front, turned, side, under their pictures: SEX=f python3 bald.py out n.."
import sys,numpy as np,lab as L,ref,faces as F
from PIL import Image
ns=sys.argv[2:]; J=[]
for n in ns:
    P=np.load(f'face_{n}.npy'); q,_=L.pose(P,ref.turns(P)); q=q[:L.S]; f=F.Face(n); z=f.z(230)
    for v in('front',(35,3),'side'): J.append(dict(p=q,view=v,out=f'/tmp/c/{len(J)}.png',centre=((0 if v=='front' else -.03 if v!='side' else -.075),z),scale=1750,size=(440,480),sub=1))
L.clay(J); o=Image.new('RGB',(440*len(ns),480*4),'white')
for i,n in enumerate(ns):
    t=Image.open(f't_{n}.png').convert('RGB'); s=t.size[0]/2040; o.paste(t.crop([int(v*s) for v in(20,0,410,420)]).resize((440,474)),(440*i,0))
    for j in range(3): m=Image.open(f'/tmp/c/{i*3+j}.png').convert('RGBA'); o.paste(m,(440*i,480*(j+1)),m)
o.save(sys.argv[1])
