"""How much of the sky each point of a pawn's body sees (0 inside the mouth and nose, about .5 on open skin): vis_<sex>.npy, used by every kin's shaping."""
import numpy as np; from kinfit import *; from embreex import rtcore_scene as rs; from embreex.mesh_construction import TriangleMesh
for s in('CreatorFemale','CreatorMale'):
    D=np.load(s+'.npz'); p=D['body_co'].astype(float); T=tri(faces(D,'body')); N=vnorm(p,T); S=rs.EmbreeScene(); TriangleMesh(S,p[T].astype('f4')); eT=tri(faces(D,'eyes')); TriangleMesh(S,D['eyes_co'].astype('f4')[eT]); rng=np.random.default_rng(0); v=np.zeros(len(p)); n=256
    for _ in range(n): d=rng.normal(size=3); d/=np.linalg.norm(d); f=N@d>0; h=S.run((p+N*2e-4).astype('f4'),np.tile(d,(len(p),1)).astype('f4')); v+=f*(h<0)*(N@d)
    v*=4/n; np.save('vis_'+s+'.npy',v/2 if 0 else v); np.save('vis_%d.npy'%len(p),v); print(s,np.percentile(v,[5,25,50,90]),(v<.07).sum())
