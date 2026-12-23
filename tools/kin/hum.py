import numpy as np,json,sys
def faces(D,k):
    ls=D[k+'_ls'];lv=D[k+'_lv'];i=np.r_[0,np.cumsum(ls)]
    return [lv[a:b].tolist() for a,b in zip(i[:-1],i[1:])]
def scene(name,parts,views,at,dist,**k):
    A={}
    for n,(v,f,c) in parts.items():
        A[n+'_v']=np.asarray(v,'f4'); F=np.empty(len(f),object); F[:]=[tuple(x) for x in f]; A[n+'_f']=F
    np.savez(name+'_s.npz',**A)
    json.dump(dict(npz=name+'_s.npz',meshes={n:list(p[2]) for n,p in parts.items()},views=views,at=list(map(float,at)),dist=dist,out=name,**k),open(name+'.json','w'))
