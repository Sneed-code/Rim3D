"""The groove over the nose's wing: the plain body has a tight fold there, which a wider nose pulls into a thin cut line across its top.
soft_(P) lays the points round every fold sharper than `most` degrees in the nose a little apart; the wing keeps its round edge at the cheek."""
import numpy as np,lab as L,solve as Q
S=L.S; Fa=L.H.faces; adj={}
for i,f in enumerate(Fa):
    for a,b in zip(f,np.roll(f,-1)): adj.setdefault((min(a,b),max(a,b)),[]).append(i)
PR=np.array([(v[0],v[1]) for v in adj.values() if len(v)==2]); ED=np.array([k for k,v in adj.items() if len(v)==2]); E=L.H.edges; DEG=np.maximum(np.bincount(E[:,0],minlength=S),1)
def mean(x): return np.stack([np.bincount(E[:,0],x[E[:,1],k],S) for k in range(x.shape[1])],1)/DEG[:,None]
def sharp(q):
    a,b,c,d=(q[Fa[:,i]] for i in range(4)); n=np.cross(c-a,d-b); n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-12); return np.degrees(np.arccos(np.clip((n[PR[:,0]]*n[PR[:,1]]).sum(1),-1,1)))
def place(sex):
    B=L.base(sex)[:S]; return (abs(B[:,0])<.024)&(abs(B[:,0])>.004),B
def soft_(P,box,most=22,rounds=10,part=1.):
    "box: which points may move"
    q=P[:S].copy(); s=sharp(q); w=np.zeros((S,1)); 
    for k in(0,1): np.maximum.at(w[:,0],ED[:,k],np.clip((s-most)/15,0,1))
    w*=box[:,None]; print('folds',int((w>.2).sum()),'sharpest',round(s[(box[ED]>0).all(1)].max()))
    for _ in range(3): w=np.maximum(w,.9*mean(w))*box[:,None]
    for _ in range(rounds): q+=.5*part*w*(mean(q)-q)
    print('   after',round(sharp(q)[(box[ED]>0).all(1)].max())); o=P.copy(); o[:S]=q; return o
def nose(P,sex,**k):
    B=L.base(sex)[:S]; z=np.median(B[[7047,7050,7052],2]); y=B[7047,1]; box=(abs(B[:,0])<.022)&(abs(B[:,0])>.003)&(B[:,2]>z-np.where(abs(B[:,0])>.0125,.014,.0045))&(B[:,2]<z+.016)&(B[:,1]<y+.022); return soft_(P,box*np.interp(abs(B[:,0]),[.0115,.0150],[1,.07]),**k)
if __name__=='__main__':
    import sys,ref
    for n in sys.argv[1:]: P=nose(np.load(f'old/face_{n}.npy'),ref.SEX,rounds=30); np.save(f'face_{n}.npy',P)
