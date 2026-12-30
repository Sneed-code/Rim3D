"""The body builds (mh_builds.py) on the kin's own copy of the body: python3 builds.py <MakeHuman data> writes b_<body>.npz"""
import sys,gzip; import numpy as np; from scipy.spatial import cKDTree
sys.path.insert(0,'/home/user/rim3d/tools/makehuman'); import mh_builds as B
H=B.Human(sys.argv[1])
for sex,s in(('CreatorMale','m'),('CreatorFemale','f')):
    D=np.load('/home/user/kin/'+sex+'.npz'); V=D['body_co'].astype(float); base=B.metres(H.rest+H.macro(**B.BASE[s]))[:B.SKIN]; base=base[np.unique(H.faces)] if 0 else base
    k=np.ptp(V[:,2])/np.ptp(base[:,2]); p=base*k; p+=[(V[:,0].max()+V[:,0].min())/2-(p[:,0].max()+p[:,0].min())/2,0,V[:,2].min()-p[:,2].min()]
    top=V[:,2]>V[:,2].max()-.25; tp=p[:,2]>p[:,2].max()-.25; p[:,1]+=V[top,1].mean()-p[tp,1].mean()
    for _ in range(6): d,j=cKDTree(p).query(V); p+=np.median((V-p[j])[V[:,2]>V[:,2].max()-.45],0)
    d,j=cKDTree(p).query(V,k=4); w=1/(d+1e-3)**2; w/=w.sum(1,keepdims=True); hi=V[:,2]>V[:,2].max()-.45
    print(sex,'scale',round(k,4),'far cm: head',(d[hi,0]*100).max().round(2),np.median(d[hi,0]*100).round(2),'all',(d[:,0]*100).max().round(2)); out={}
    for n in('obese','massive','petite','bigboned'):
        m=np.zeros_like(H.rest); r=np.loadtxt(gzip.open(f'/home/user/rim3d/assets/mh_builds/{s}_{n}.target.gz')); m[r[:,0].astype(int)]=r[:,1:]; q=B.metres(m)[:B.SKIN]*k; out[n]=(q[j]*w[...,None]).sum(1)
    K=list(D['body_keys']); out['obese']+=D['body_d'][K.index('Heavy')]; out['massive']+=D['body_d'][K.index('Muscular')]; np.savez('b_'+sex+'.npz',**{n:x.astype('f4') for n,x in out.items()})
