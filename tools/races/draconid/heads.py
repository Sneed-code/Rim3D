import sys,pickle,numpy as np,rend; from PIL import Image
s=sys.argv[1]; F=pickle.load(open(f'w/F_{s}.pkl','rb')); h=F['head']
Image.fromarray(np.hstack([rend.render(F['P'],F['T'],F['col'],F['rough'],h,y,5,.56 if s=='m' else .48,(660,600),ao=8,sun=3,ground=F['z0']-3) for y in(0,38,90)])).save(f'w/hd_{s}.jpg',quality=88)
