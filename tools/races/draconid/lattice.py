"""big scales in even slanting rows, as on the sheet: a staggered grid wrapped round each limb and the trunk; heads, hands and feet keep their own spread"""
import numpy as np,rend
from scipy.spatial import cKDTree as KT
unit=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-12)
class Lat:
    def __init__(s,C,N,d,la,lc): s.C,s.N=C,N; d=d-(d*N).sum(1)[:,None]*N; s.d=unit(d); s.s=np.cross(N,s.d); s.la,s.lc=la,lc; s.sz=np.sqrt(la*lc); s.tree=KT(C)
    def at(s,Q,NQ,lap=None,wide=12,p=1.28):
        n=len(Q); I=np.zeros(n,int); O=np.zeros((n,4)); 
        for i in range(0,n,200000):
            q=Q[i:i+200000]; j=s.tree.query(q,k=wide,workers=-1)[1]; v=q[:,None]-s.C[j]; a=(v*s.d[j]).sum(-1)/s.la[j]; c=(v*s.s[j]).sum(-1)/s.lc[j]; u=(v*s.N[j]).sum(-1)/s.sz[j]; m=(np.abs(a)**p+np.abs(c)**p)**(1/p)+.35*np.abs(u)+3*((NQ[i:i+200000,None]*s.N[j]).sum(-1)<-.1)+(s.off[j] if hasattr(s,'off') else 0); k=np.argsort(m,1)[:,:2]; r=np.arange(len(q)); I[i:i+200000]=j[r,k[:,0]]; O[i:i+200000]=np.c_[a[r,k[:,0]],c[r,k[:,0]],(m[r,k[:,1]]-m[r,k[:,0]])*.62,m[r,k[:,0]]]
        return I,O
def lay(P,N,T,zone,B,old,sz_old,count,asp=1.25):
    """zone: per point name index array {name:weight}; B joints cm; old: Laid with the usual spread; count {name: scales round}"""
    X,NX,tr,ti,bb=rend.refine(P,N,T,levels=2); names=list(zone); W=np.array([zone[k] for k in names]); w=(W[:,T[ti]]*bb[None]).sum(-1); own=w.argmax(0); C=[];NN=[];D=[];LA=[];LC=[]
    for zi,nm in enumerate(names):
        if nm not in count: continue
        m=np.where(own==zi)[0]; x=X[m]; line=np.array([B[b] for b in count[nm][1]]); seg=np.diff(line,axis=0); L=np.linalg.norm(seg,axis=1); u=unit(seg); cum=np.r_[0,np.cumsum(L)]
        t=np.array([((x-line[i])@u[i]) for i in range(len(u))]); lo=np.r_[-60.,np.zeros(len(u)-1)]; hi=np.r_[L[:-1],[60]]; tc=np.clip(t,lo[:,None],hi[:,None]); dd=np.array([np.linalg.norm(x-(line[i]+tc[i][:,None]*u[i]),axis=1) for i in range(len(u))]); k=dd.argmin(0); S=cum[k]+tc[k,np.arange(len(x))]; rv=x-(line[k]+tc[k,np.arange(len(x))][:,None]*u[k]); ref=np.array([0,-1.,0]); e1=unit(ref-(u@ref)[:,None]*u); e2=np.cross(u,e1); th=np.arctan2((rv*e2[k]).sum(1),(rv*e1[k]).sum(1)); rad=np.linalg.norm(rv,axis=1)
        g=np.arange(S.min(),S.max()+1,1.); rb=np.array([np.median(rad[np.abs(S-q)<1.5]) if (np.abs(S-q)<1.5).any() else np.nan for q in g]); rb=np.interp(g,g[~np.isnan(rb)],rb[~np.isnan(rb)]); rb=np.convolve(np.pad(rb,4,mode='edge'),np.ones(9)/9,'valid'); n=count[nm][0]
        q=S.min(); row=0; tree=KT(np.c_[S/rb.mean(),np.cos(th),np.sin(th)]); 
        while q<S.max():
            r=np.interp(q,g,rb); w_=2*np.pi*r/n; a=(np.arange(n)+.5*(row%2))*2*np.pi/n; d,i=tree.query(np.c_[np.full(n,q/rb.mean()),np.cos(a),np.sin(a)]); ok=d*r<w_*.45; i=i[ok]; C.append(x[i]); NN.append(NX[m][i]); D.append(u[k[i]]); wl=2*np.pi*np.maximum(rad[i],r*.5)/n; wl=np.minimum(wl,w_*1.35); LC.append(wl*.52); LA.append(wl*.52*asp); q+=w_*asp*.5; row+=1
    C,NN,D,LA,LC=map(np.concatenate,(C,NN,D,LA,LC)); sz=np.sqrt(LA*LC)
    # thin out where two grids meet or a surface bunches up
    tr_=KT(C); keep=np.ones(len(C),bool)
    d,j=tr_.query(C,k=8)
    for i in np.argsort(-sz):
        if keep[i]: b=j[i][(d[i]<.62*sz[i])&(j[i]!=i)]; keep[b]=False
    zi=w; lat=np.isin(own,[names.index(k) for k in count]); ko=KT(X).query(old.C)[1]; use=~lat[ko]; Co=old.C[use]; d=KT(C[keep]).query(Co)[0]; use[np.where(use)[0][d<.55*sz_old[use]]]=False
    return Lat(np.r_[C[keep],old.C[use]],np.r_[NN[keep],old.N[use]],np.r_[D[keep],old.d[use]],np.r_[LA[keep],old.la[use]],np.r_[LC[keep],old.lc[use]])
