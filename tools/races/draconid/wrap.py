"""cloth stretched over a body: the body's solid is closed over its hollows, rounded, grown a little and cut along a rule's edge. cm, bind pose"""
import numpy as np
from scipy.spatial import cKDTree as KT
from scipy.ndimage import distance_transform_edt as edt,gaussian_filter as gf
from skimage.measure import marching_cubes
def clip(P,T,e):
    "keep where e>0, cut exactly along e=0"
    P=list(map(tuple,P)); e=list(e); out=[]; cut={}
    def mid(a,b):
        k=(min(a,b),max(a,b))
        if k not in cut: t=e[a]/(e[a]-e[b]); cut[k]=len(P); P.append(tuple(np.array(P[a])*(1-t)+np.array(P[b])*t)); e.append(0.)
        return cut[k]
    E=np.array(e); s=(E[T]>0).sum(1); out+=T[s==3].tolist()
    for t,n in zip(T[(s==1)|(s==2)],s[(s==1)|(s==2)]):
        i=[j for j in range(3) if (e[t[j]]>0)==(n==1)][0]; a,b,c=t[i],t[(i+1)%3],t[(i+2)%3]; p,q=mid(a,b),mid(a,c)
        out+=[[a,p,q]] if n==1 else [[p,b,c],[p,c,q]]
    P=np.array(P); u,inv=np.unique(np.array(out),return_inverse=True); return P[u],inv.reshape(-1,3),np.array(e)[u]
def wrap(X,N,lo,hi,rule,close=5.,sig=1.2,off=.45,h=.55,ell=None):
    X,N=X[::3],N[::3]; lo,hi=np.array(lo,float)-close-2,np.array(hi,float)+close+2; n=np.ceil((hi-lo)/h).astype(int); G=np.stack(np.meshgrid(*[lo[i]+np.arange(n[i])*h for i in range(3)],indexing='ij'),-1).reshape(-1,3); d,j=KT(X).query(G,workers=-1); s=np.where(((G-X[j])*N[j]).sum(1)>0,d,-d)
    if ell is not None: r=np.array(ell[1]); s=np.minimum(s,(np.linalg.norm((G-ell[0])/r,axis=1)-1)*r.min())
    s=s.reshape(n)
    fat=s<close; D=edt(fat)*h-edt(~fat)*h; solid=close-D      # signed: <0 inside the closed body
    f=gf(solid,sig/h); P,T,_,_=marching_cubes(f,off); P=P*h+lo; T=T[:,::-1]
    from rend import refine; from qclay import vn; nn=vn(P,T); c=np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]]); 
    g=KT(X).query(P)[1]; 
    if np.median((nn*N[g]).sum(1))<0: T=T[:,::-1]; nn=-nn
    P,nn,T,_,_=refine(P,nn,T,levels=1); k=((P>lo+close+1.9)&(P<hi-close-1.9)).all(1); e=np.where(k,rule(P,nn),-9); return clip(P,T,e)
