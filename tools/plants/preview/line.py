"""python3 line.py out.jpg spacing 'Name:age[:lod[:var]]' ...   eye-level line-up"""
import sys,random,math; sys.path.insert(0,'/home/user/rim3d/tools/plants')
import numpy as np, kit, render as R
from recipes import RECIPES
A='/home/user/jp/atlas'; kit.ATLAS=kit.Atlas(A)
out,sp=sys.argv[1],float(sys.argv[2]); it=sys.argv[3:]
R.scene(1500,800,36,'/home/user/jp/hdri/kloofendal_misty_morning_puresky_2k.hdr',0.9,0.3)
x=0;H=0;xs=[]
for s in it:
    p=(s.split(':')+['0','0'])[:4] if s.count(':')==1 else (s.split(':')+['0'])[:4]
    b=kit.Builder(int(p[2])); RECIPES[p[0]]['fn'](b,random.Random(f'{p[0]}{p[1]}{p[3]}'),p[1])
    v=b.arrays()[0]; at=RECIPES[p[0]]['attach']; z=0
    if at!='Ground': z=max(0.3,-v[:,2].min()+0.1)
    w=max(-v[:,0].min(),0)
    x+=w; R.place(R.mesh(b,A),x,0,z); xs.append(x); x+=max(v[:,0].max(),0)+sp; H=max(H,v[:,2].max()+z)
W=x-sp
R.ground('/home/user/jp/hdri/brown_mud_leaves_01',size=max(60,W*3),tile=1.8)
R.sun((0.45,0.7,-0.75),3.5)
d=max(W/2/0.62, H*0.62/0.33)*1.02
eye=1.65 if H<60 and H>1.2 else 0.7
R.camera((W/2,-d,min(eye,H*0.8)),(W/2,0,max(H*0.46,0.3)),lens=29)
R.shoot(out); print(out,round(W,1),round(H,1))
