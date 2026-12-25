"""Fits a pawn's own head to an animal's: thin-plate warp from marked points, then a pull onto the animal's surface."""
import numpy as np, scipy.sparse as sp, scipy.sparse.csgraph, scipy.sparse.linalg as sl
from scipy.spatial import cKDTree
from hum import faces,scene
import os
KIN=os.environ.get('KIN','panther')            # which kin the scripts are making: panther, wolf
SRC={'panther':'leo','wolf':'wolf','fox':'fox','lizard':'liz','snake':'snk'}[KIN]

def tps(src,dst,lam=1e-4):
    n=len(src); K=np.linalg.norm(src[:,None]-src[None],axis=2); P=np.c_[np.ones(n),src]
    A=np.zeros((n+4,n+4)); A[:n,:n]=K+lam*np.eye(n); A[:n,n:]=P; A[n:,:n]=P.T
    c=np.linalg.solve(A,np.r_[dst-src,np.zeros((4,3))])
    def f(x):
        x=np.asarray(x,float); return x+np.linalg.norm(x[:,None]-src[None],axis=2)@c[:n]+np.c_[np.ones(len(x)),x]@c[n:]
    return f
def tri(F): return np.array([(f[0],f[i],f[i+1]) for f in F for i in range(1,len(f)-1)])
def vnorm(p,t):
    n=np.cross(p[t[:,1]]-p[t[:,0]],p[t[:,2]]-p[t[:,0]]); N=np.zeros_like(p)
    for i in range(3): np.add.at(N,t[:,i],n)
    return N/np.maximum(np.linalg.norm(N,axis=1),1e-12)[:,None]
def ss(a,b,x): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
def lap(n,t):
    e=np.vstack([t[:,[0,1]],t[:,[1,2]],t[:,[2,0]]]); e=np.unique(np.sort(e,axis=1),axis=0)
    A=sp.coo_matrix((np.ones(len(e)*2),(np.r_[e[:,0],e[:,1]],np.r_[e[:,1],e[:,0]])),(n,n)).tocsr()
    d=np.asarray(A.sum(1)).ravel(); return sp.diags(1/np.maximum(d,1))@A-sp.eye(n),A
def surf_samples(p,t,k=6):
    a,b,c=(p[t[:,i]] for i in range(3)); n=np.cross(b-a,c-a); ln=np.linalg.norm(n,axis=1); n=n/np.maximum(ln,1e-12)[:,None]
    S=[];N=[]
    for i in range(k+1):
        for j in range(k+1-i):
            u,v=i/k,j/k; S.append(a+(b-a)*u+(c-a)*v); N.append(n)
    return np.vstack(S),np.vstack(N)
# marked points in cm from the middle between the eyes: human, leopard. x>0 is mirrored.
MARK=[((0,-2.55,.3),(0,-3.4,.2)),((0,-3.1,-1.1),(0,-4.6,-1.8)),((0,-4.12,-2.45),(0,-6.4,-4.25)),((0,-4.05,-3.0),(0,-6.4,-4.9)),
((0,-2.85,-4.2),(0,-5.5,-5.75)),((0,-3.05,-5.2),(0,-5.0,-6.45)),((0,-2.45,-5.95),(0,-4.2,-6.9)),((0,-2.4,-6.1),(0,-3.9,-7.05)),((0,-2.4,-6.7),(0,-3.5,-7.7)),
((0,-1.85,-7.5),(0,-3.3,-8.2)),((0,-1.85,-8.3),(0,-2.75,-8.95)),((0,-.8,-9.8),(0,-1.5,-9.5)),((0,2,-9.8),(0,2,-9.0)),
((0,-2.45,2),(0,-3.25,1.9)),((0,-2.05,4),(0,-2.2,3.8)),
((1.5,-2.35,-3.4),(1.95,-5.15,-4.35)),((.9,-3.0,-3.55),(1.15,-5.55,-5.0)),((1.3,-2.75,-2.6),(1.75,-5.3,-3.6)),
((2.25,-1.4,-6.1),(4.0,0,-5.9)),((1.1,-2.6,-5.93),(1.6,-3.9,-7.2)),((1.1,-2.3,-6.2),(1.55,-3.7,-7.32)),((1.6,-2.2,-4.9),(2.3,-4.6,-5.8)),
((1.2,-1.9,-7.6),(1.8,-2.9,-8.3)),((1.0,-2.4,1.0),(1.5,-3.25,.7)),((2.9,-1.9,1.35),(3.4,-2.35,1.5)),((4.3,-1.0,.95),(5.0,-1.15,1.45)),((5.3,.5,-2.0),(6.0,.5,-2.1)),((5.0,1.3,-5.0),(5.9,1.5,-4.6))]
if KIN=='wolf':   # the same points on the dog's head (see dogn.py)
    DOG=[(0,-2.2,.1),(0,-4.3,-1.0),(0,-7.3,-2.75),(0,-7.5,-3.7),(0,-7.05,-5.0),(0,-6.8,-5.9),(0,-6.4,-6.85),(0,-6.2,-7.0),(0,-5.7,-7.7),(0,-5.4,-8.3),(0,-4.5,-8.9),(0,-2.8,-9.5),(0,1.5,-9.4),(0,-1.0,1.9),(0,-.3,3.6),
         (1.7,-6.6,-3.8),(.95,-7.2,-4.0),(1.5,-6.7,-2.9),(3.9,-1.0,-7.9),(2.0,-5.4,-7.6),(1.95,-5.2,-7.75),(2.5,-5.5,-5.9),(1.9,-4.5,-8.5),(1.5,-1.4,.9),(3.2,-1.3,1.7),(4.8,-.3,1.3),(6.6,.8,-2.2),(6.0,1.2,-5.2)]
    MARK=[(m[0],d) for m,d in zip(MARK,DOG)]
if KIN=='fox':    # and on the fox's (see foxn.py)
    FOX=[(0,-2.0,.1),(0,-3.7,-1.3),(0,-7.1,-3.55),(0,-7.7,-4.3),(0,-7.4,-5.5),(0,-6.9,-6.5),(0,-6.0,-7.55),(0,-5.7,-7.7),(0,-5.5,-8.0),(0,-5.0,-8.3),(0,-4.0,-8.35),(0,-1.5,-8.3),(0,2,-8.2),(0,-1.3,1.7),(0,.1,3.4),
         (1.4,-7.0,-4.5),(.7,-7.55,-5.0),(1.2,-6.7,-3.8),(3.6,-.5,-6.4),(1.6,-5.4,-7.4),(1.5,-5.2,-7.65),(2.2,-5.6,-5.9),(1.5,-4.4,-8.2),(1.4,-1.8,.9),(3.3,-1.3,1.6),(5.1,-.2,1.5),(6.6,1.2,-2.2),(5.6,1.8,-5.2)]
    MARK=[(m[0],d) for m,d in zip(MARK,FOX)]
def sideways(q): q=np.array(q,float); return np.vstack([q,q[q[:,0]>1e-6]*[-1,1,1]])
