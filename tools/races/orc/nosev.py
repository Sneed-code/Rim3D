import sys,numpy as np,lab as L,ref,faces as F
from PIL import Image
ns=sys.argv[2:]; J=[]
for n in ns:
    P=np.load(f'face_{n}.npy'); q,_=L.pose(P,ref.turns(P)); q=q[:L.S]; f=F.Face(n); z=f.z(f.h['wing'][1]-5)
    for v,c in(('front',(0,z)),('side',(-.09,z)),((-35,3),(.075,z))): J.append(dict(p=q,view=v,out=f'/tmp/c/n{len(J)}.png',centre=c,scale=4200,size=(440,440),sub=1))
L.clay(J); o=Image.new('RGB',(440*len(ns),440*4),'white')
for i,n in enumerate(ns):
    t=Image.open(f't_{n}.png').convert('RGB'); s=t.size[0]/2040; o.paste(t.crop([int(v*s) for v in(133,110,293,270)]).resize((440,440)),(440*i,0))
    for j in range(3): m=Image.open(f'/tmp/c/n{i*3+j}.png').convert('RGBA'); o.paste(m,(440*i,440*(j+1)),m)
o.save(sys.argv[1])
