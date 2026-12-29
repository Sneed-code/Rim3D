"the insides of the nostrils, told by how little of the outside they see (once): SEX=f -> nostril_f.npy"
import numpy as np,lab as L,ref,trimesh,solve as Q
S=L.S; B=L.base(ref.SEX)[:S]; F=L.H.faces; t=np.vstack([F[:,[0,1,2]],F[:,[0,2,3]]]); t=t[(t[:,0]!=t[:,2])&(t[:,1]!=t[:,2])&(t<S).all(1)]
import fitface as FF; tip=B[FF.IDS['tip']]; near=np.nonzero(np.linalg.norm((B-tip)*[1.6,.8,1],axis=1)<.055)[0]; m=trimesh.Trimesh(B,t[(np.linalg.norm(B[t].mean(1)-tip,axis=1)<.09)],process=False); n=Q.normals(B)
g=np.random.default_rng(0).normal(size=(160,3)); g/=np.linalg.norm(g,axis=1)[:,None]; g=g[g[:,1]<.5]
o=[]
for i in near:
    d=g[g@n[i]>.05]; hit=m.ray.intersects_any(np.repeat((B[i]+n[i]*2e-4)[None],len(d),0),d); o.append(1-hit.mean())
o=np.array(o); s=np.zeros(S,bool); s[near[o<.16]]=1; s&=(np.abs(B[:,0])>.002); s|=s[Q.MIR]; print(s.sum(),np.histogram(o,8)); print(B[s].min(0)-tip,B[s].max(0)-tip); np.save(f'nostril_{ref.SEX}.npy',s)
