"clay body beside the woman's picture, large: SEX=f python3 cmpbody.py out.png [file.npy]"
import sys,numpy as np,lab as L,ref
from PIL import Image
P=np.load(sys.argv[2] if len(sys.argv)>2 else 'bodyf.npy'); q,_=L.pose(P,ref.turns(P)); q=q[:L.S]
L.clay([dict(p=q,view=v,out=f'/tmp/c/{i}.png',centre=c,scale=690,size=(620,1000),sub=1) for i,(v,c) in enumerate((('front',(0,-.12)),('back',(0,-.12)),('side',(0,-.12)),((35,5),(0,-.12))))])
r=Image.open('/tmp/b.png').convert('RGB'); o=Image.new('RGB',(2480,1000),'white')
for i in range(4): o.paste(Image.open(f'/tmp/c/{i}.png').convert('RGB'),(620*i,0))
o.save(sys.argv[1])
