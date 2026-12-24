import os,sys; os.environ['KIN']='snake'
import lizd,qclay,numpy as np
s=sys.argv[1]; G=lizd.design(s); np.savez('G_%s.npz'%s,Y=G['Y'],nst=G['nostril'])
k=G['near'][G['T']].all(1); 
from kinfit import tri; from hum import faces
P=np.vstack([G['Y'],G['ye']]); t=np.vstack([G['T'][k],tri(faces(G['D'],'eyes'))+len(G['Y'])]); C=np.r_[np.full((len(G['Y']),3),.42),np.full((len(G['ye']),3),(.25,.12,.03))]
qclay.sheet([qclay.shot(P,t,(0,-3,-3),a,b,22,700,col=C) for a,b in((0,0),(40,6),(88,0),(30,-30))],4,'cl_%s.jpg'%s)
