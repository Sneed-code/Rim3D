import sys,figure,rend,numpy as np; from PIL import Image
sex=sys.argv[1]; o=[]
for a in sys.argv[2:]:
    n,k,y=a.split(','); F=figure.make(sex,levels=2,clip=(n,int(k))); q=F['q']; c=(q.max(0)+q.min(0))/2; o.append(rend.render(F['P'],F['T'],F['col'],F['rough'],(c[0],c[1]+.12,F['z0']+.85),float(y),8,2.2,(520,500),ao=8,sun=3,ground=F['z0'])); 
Image.fromarray(np.hstack(o)).save(f'w/mv_{sex}.jpg',quality=88)
