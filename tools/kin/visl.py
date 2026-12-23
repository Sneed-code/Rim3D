import sys,numpy as np
sys.path.insert(0,'/home/user/kin')
from mathutils.bvhtree import BVHTree
from mathutils import Vector
from kinfit import *
L=np.load(SRC+'skin.npz'); p=L['p']*100; t=L['t']; S,SN=surf_samples(p,t,5); b=BVHTree.FromPolygons(p.tolist(),t.tolist())
i=np.where((S[:,1]<7)&(S[:,2]>-11)&(S[:,2]<9))[0]; g=np.random.default_rng(1).normal(size=(40,3)); g/=np.linalg.norm(g,axis=1)[:,None]
v=np.zeros(len(S))
for k in i:
    d=g[(g@SN[k])>.2]; o=Vector(S[k]+SN[k]*.03); v[k]=np.mean([b.ray_cast(o,Vector(q),9.)[0] is None for q in d])
np.save('vis'+SRC+'.npy',v); print('LEO',len(i),(v>.35).sum())
