import sys,pickle,numpy as np; import rend; from PIL import Image
# crop.py sex out view... view = x,y,z,yaw,pitch,width (z from the ground)
F=pickle.load(open(f'w/F_{sys.argv[1]}.pkl','rb')); o=[]
for v in sys.argv[3:]:
    x,y,z,a,p,w=map(float,v.split(',')); o.append(rend.render(F['P'],F['T'],F['col'],F['rough'],(x,y,F['z0']+z),a,p,w,(620,620),ao=10,sun=4,ground=F['z0']))
Image.fromarray(np.hstack(o)).save(sys.argv[2],quality=90)
