"""fits a figure's skin to pictures: outlines from several sides and picked places, as smooth moves of the mesh's own points"""
import numpy as np,cv2,scipy.sparse as sp,scipy.sparse.linalg as sl,lab as L,ref
from scipy.spatial import cKDTree
S=L.S; F=L.H.faces; E=L.H.edges
A=sp.coo_matrix((np.ones(len(E)),(E[:,0],E[:,1])),shape=(S,S)).tocsr(); A.data[:]=1; deg=np.asarray(A.sum(1)).ravel(); LAP=sp.identity(S)-sp.diags(1/np.maximum(deg,1))@A
p0=L.base('m')[:S]; MIR=cKDTree(p0).query(p0*[-1,1,1])[1]
def normals(p):
    n=L.H.normals(p); return n
def rmask(view):
    im=cv2.imread(ref.REF[view][0]); hsv=im.astype(int); m=((im.min(2)<215)).astype('u1')
    if view!='front': 
        x0,_,x1,_=ref.REF[view][1]; m[:,:x0]=0; m[:,x1:]=0
    elif ref.SEX=='m': m[:,790:]=0
    else: m[:,:845]=0
    m=cv2.morphologyEx(m,cv2.MORPH_OPEN,np.ones((3,3),'u1')); n,lab,st,_=cv2.connectedComponentsWithStats(m); k=1+st[1:,4].argmax(); m=(lab==k).astype('u1')
    inv=1-m; n,lab,st,_=cv2.connectedComponentsWithStats(inv); 
    for i in range(1,n):
        if st[i,4]<60: m[lab==i]=1
    return m
def to_px(p,view):
    if view=='front': return np.c_[ref.CF+p[:,0]*ref.SF,ref.GF-(p[:,2]-ref.Z0)*ref.SF]
    if view=='side': return np.c_[ref.HEEL+(p[:,1]-ref.YH)*ref.SS,ref.GS-(p[:,2]-ref.Z0)*ref.SS]
    return np.c_[ref.BX-p[:,0]*ref.SS,ref.GS-(p[:,2]-ref.Z0)*ref.SS]
AX=dict(front=(np.array([1,0,0]),np.array([0,0,1]),np.array([0,-1,0])),side=(np.array([0,1,0]),np.array([0,0,1]),np.array([1,0,0])),back=(np.array([-1,0,0]),np.array([0,0,1]),np.array([0,1,0])))
def contour(mask,k=8):
    """outline points with outward normals (picture axes, y down), sampled every 3 px"""
    b=cv2.GaussianBlur(mask.astype('f4'),(0,0),2); gx=cv2.Sobel(b,cv2.CV_32F,1,0); gy=cv2.Sobel(b,cv2.CV_32F,0,1); P,N=[],[]
    for c in cv2.findContours(mask,cv2.RETR_LIST,cv2.CHAIN_APPROX_NONE)[0]:
        c=c[::3,0]; 
        if len(c)<12: continue
        n=-np.c_[gx[c[:,1],c[:,0]],gy[c[:,1],c[:,0]]]; l=np.linalg.norm(n,axis=1); ok=l>1e-3; P.append(c[ok]); N.append(n[ok]/l[ok,None])
    return np.concatenate(P).astype(float),np.concatenate(N)
def model_mask(px,faces,shape):
    m=np.zeros(shape,'u1'); q=np.round(px*16).astype(np.int32)
    for f in faces: cv2.fillConvexPoly(m,q[f],1,shift=4)
    return m
def lines(polys,step=3):
    """hand drawn outline pieces: [(points, sign)]: outward is to the right of the way walked (sign 1)"""
    P,N=[],[]
    for pts,sg in polys:
        pts=np.array(pts,float); t=np.r_[0,np.cumsum(np.linalg.norm(np.diff(pts,axis=0),axis=1))]; s=np.arange(0,t[-1],step)
        from scipy.interpolate import PchipInterpolator as PI
        q=np.c_[PI(t,pts[:,0])(s),PI(t,pts[:,1])(s)]; d=np.gradient(q,axis=0); d/=np.linalg.norm(d,axis=1,keepdims=True); P.append(q); N.append(np.c_[-d[:,1],d[:,0]]*sg)
    return np.concatenate(P),np.concatenate(N)
def match(p,n,view,verts,faces,rP,rN,shape,far,own=None,agree=.7):
    """rows (vertex, direction, how far) that bring this layer's outline onto the picture's"""
    px=to_px(p,view); s=ref.SF if view=='front' else ref.SS; mm=model_mask(px,faces,shape); mP,mN=contour(mm); r,u,d=AX[view]
    edge=verts[np.abs(n[verts]@d)<.45]; tr=cKDTree(px[edge]); rows=[]
    rt=cKDTree(np.c_[rP,rN*25]); mt=cKDTree(np.c_[mP,mN*25])
    for a,b,na,nb,flip in((mP,rP,mN,rN,0),(rP,mP,rN,mN,1)):
        dist,i=(rt if not flip else mt).query(np.c_[a,na*25]); q=b[i]; ok=((na*nb[i]).sum(1)>agree)&(np.linalg.norm(a-q,axis=1)<far*s)
        m_,t_,nn=(a[ok],q[ok],nb[i][ok]) if not flip else (q[ok],a[ok],na[ok])
        dd,v=tr.query(m_); k=dd<9
        for vi,x,y,nr in zip(edge[v[k]],px[edge[v[k]]],t_[k],nn[k]):
            g=(y-x)@nr/s; rows.append((vi,r*nr[0]-u*nr[1],g))
    return rows
def solve(rows,lap=3.,keep=.02,lock=None,pairs=()):
    """rows: (vertex, unit direction, distance[, weight]); pts same. smooth D (S,3)"""
    rows=[(*r,1.) if len(r)==3 else r for r in rows]; I,Jc,V,b=[],[],[],[]; 
    for k,(v,d,g,w) in enumerate(rows):
        for a in range(3): I.append(k); Jc.append(3*v+a); V.append(d[a]*w)
        b.append(g*w)
    k=len(b)
    for i,j,g,w in pairs:
        for a in range(3): I+=[k,k]; Jc+=[3*i+a,3*j+a]; V+=[w,-w]; b.append(g[a]*w); k+=1
    C=sp.coo_matrix((V,(I,Jc)),shape=(len(b),3*S)).tocsr()
    M=C.T@C+sp.kron(lap*30*BIL+lap*.3*MEM,sp.identity(3))+keep**2*sp.identity(3*S)
    if lock is not None: M=M+sp.diags(np.repeat(lock*50.,3))
    f=sl.splu(M.tocsc(),permc_spec='MMD_AT_PLUS_A',diag_pivot_thresh=0.,options=dict(SymmetricMode=True)); return f.solve(C.T@np.array(b)).reshape(S,3)
BIL=(LAP.T@LAP).tocsr(); MEM=(sp.diags(deg)-A).tocsr()
def sym(D): return (D+D[MIR]*[-1,1,1])/2
