"""The skull's middle line rounded off: heads fitted by their half widths come out with a roof's ridge down the middle (light breaks there in a hard line).
The strip beside it is laid anew as one smooth sheet that runs on from both sides."""
import numpy as np,lab as L,ref,solve as Q,faces as F,scipy.sparse as sp,scipy.sparse.linalg as sl
S=L.S; E=L.H.edges; E=E[(E<S).all(1)]
A=sp.csr_matrix((np.ones(len(E)),(E[:,0],E[:,1])),(S,S)); A=((A+A.T)>0).astype(float); LAP=sp.diags(1/np.maximum(A.sum(1).A1 if hasattr(A.sum(1),'A1') else np.asarray(A.sum(1)).ravel(),1))@A-sp.identity(S)
def sharp(q,near=.03):
    "how far the way out turns over the middle line, degrees, worst and mean"
    n=Q.normals(q); return n
def sheet(q,sel,edge):
    "the points of sel laid on the smoothest dome through the middle line and what stands beside the strip (edge)"
    c=np.array([0,q[sel,1].mean(),q[sel,2].max()-.10]); d=q-c; r=np.linalg.norm(d,axis=1); u=d/r[:,None]; mid=sel&(abs(q[:,0])<1e-4); k=np.nonzero(mid|edge)[0]; ker=lambda a,b:np.linalg.norm(a[:,None]-b[None],axis=2)**3
    m=len(k); T=lambda i:np.c_[np.ones(len(i)),u[i]]; soft=np.where(mid[k],2e-3,2e-4); M=np.block([[ker(u[k],u[k])+np.diag(soft),T(k)],[T(k).T,np.zeros((4,4))]]); w=np.linalg.solve(M,np.r_[r[k],np.zeros(4)]); i=np.nonzero(sel)[0]; x=q.copy(); x[i]=c+u[i]*(ker(u[i],u[k])@w[:m]+T(i)@w[m:])[:,None]; return x
def round_(P,n,wide=.058,show=True):
    f=F.Face(n); q,A_=L.pose(P,ref.turns(P)); q=q[:S]; row=f.h['eye']-(q[:,2]-f.z0)*f.k; brow=min(b[1] for b in f.h['brow']); ears=np.zeros(S,bool); import head as h; ears|=h.EARS
    back=q[:,1]>f.y(f.h['root']-10) if 'root' in f.h else q[:,1]>0
    sel=(abs(q[:,0])<wide)&(~ears)&((row<brow-9)|(back&(row<brow+70)))&(q[:,2]>f.z0-.12)
    edge=(~ears)&(abs(q[:,0])>=wide)&((row<brow-9)|(back&(row<brow+70)))&(q[:,2]>f.z0-.12); r=Q.sym(sheet(q,sel,edge)-q); w=np.clip((brow-6-row)/10,0,1); w=np.where(back,1,w); r=r*w[:,None]
    nm=Q.normals(q); n2=Q.normals(q+r); m=sel&(abs(q[:,0])<.016)&(abs(q[:,0])>.004)
    if show: print(n,'middle line turned',round(np.degrees(np.arcsin(np.abs(nm[m,0]))).max(),1),'->',round(np.degrees(np.arcsin(np.abs(n2[m,0]))).max(),1),'deg; moved mm',round(np.abs(r).max()*1000,1))
    P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A_[:S],r); return P
if __name__=='__main__':
    import sys
    for n in sys.argv[1:]: P=np.load(f'face_{n}.npy'); np.save(f'/tmp/k_{n}.npy',round_(P,n))
