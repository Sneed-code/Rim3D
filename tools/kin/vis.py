import bpy,sys,numpy as np
sys.path.insert(0,'/home/user/kin')
from mathutils.bvhtree import BVHTree
from mathutils import Vector
from kinfit import *
from fit2 import load
for sex in('CreatorFemale','CreatorMale'):
    D,c,F,V=load(sex); T=tri(F); N=vnorm(V,T); near=np.where(V[:,2]>-24)[0]
    b=BVHTree.FromPolygons(V.tolist(),T.tolist()); g=np.random.default_rng(1).normal(size=(60,3)); g/=np.linalg.norm(g,axis=1)[:,None]
    vis=np.ones(len(V))
    for i in near:
        d=g[(g@N[i])>.15]; o=V[i]+N[i]*.02
        vis[i]=np.mean([b.ray_cast(Vector(o),Vector(q),8.0)[0] is None for q in d])
    np.save('vis_'+sex+'.npy',vis); print(sex,(vis<.05).sum(),(vis<.12).sum())
