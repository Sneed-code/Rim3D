import numpy as np
from hum import *
from PIL import Image
L=np.load('leo.npz'); v=L['v']; g=list(L['g']); W=L['w']
bn=list(L['bn']);bh=L['bh']; par=list(L['par'])
S=.0310/.0915; o=np.array([-27.8685,27.4645,1.580])
def desc(r):
    s={r}
    for b,p in zip(bn,par):
        if p in s: s.add(b)
    return s
jw=sum(W[:,g.index(b)] for b in ('bone001','bone002','bone003','bone004') if b in g)
def close(v,deg):
    # rotate the jaw up about its hinge (x axis)
    h=bh[bn.index('bone001')]; a=np.radians(deg)*jw; c,s=np.cos(a),np.sin(a); d=v-h
    return h+np.c_[d[:,0],d[:,1]*c-d[:,2]*s,d[:,1]*s+d[:,2]*c]
def norm(v): return (v-o)*S
deg=0
import sys
if len(sys.argv)>1: deg=float(sys.argv[1])
p=norm(close(v,deg)); t=L['t']; hm=p[t].mean(1); near=(np.abs(hm)<[.14,.2,.16]).all(1)&(hm[:,1]<.13)
# connected parts
import scipy.sparse as sp, scipy.sparse.csgraph as cg
key=np.round(v*1e4).astype(np.int64); _,inv=np.unique(key,axis=0,return_inverse=True); inv=inv.ravel()
tt=inv[t]; n=inv.max()+1
A=sp.coo_matrix((np.ones(len(tt)*2),(np.r_[tt[:,0],tt[:,1]],np.r_[tt[:,1],tt[:,2]])),(n,n)); nc,lab=cg.connected_components(A,False)
tl=lab[tt[:,0]]
if __name__=='__main__':
    for c in np.unique(tl[near]):
        m=(tl==c); q=p[t[m]].reshape(-1,3); print('part',c,m.sum(),(q.min(0)*100).round(1),(q.max(0)*100).round(1))
    tex=np.asarray(Image.open('leo_Leopard_Hybrid_A2_Diffuse.png').convert('RGB'))/255.
    uv=np.zeros((len(p),2)); uv[t.ravel()]=L['tuv'].reshape(-1,2)
    col=tex[np.clip(((1-uv[:,1]%1)*4095).astype(int),0,4095),np.clip((uv[:,0]%1*4095).astype(int),0,4095)]**2.2
    np.savez('leon_c.npz',c=col)
    scene('ln',dict(l=(p,t[near],(.5,.5,.5))),dict(front=(0,0),side=(90,0),low=(0,-40),q=(40,10)),(0,-.02,-.005),.95,res=[900,900])
    Z=dict(np.load('ln_s.npz',allow_pickle=True)); Z['l_c']=col; np.savez('ln_s.npz',**Z)
