"hair of the measured heads: strands rooted on the head's own skin, places in the sheet's pixels"
import sys,numpy as np,lab as L,ref,faces as F,solve as Q,extras as X,head as h
from scipy.spatial import cKDTree
S=L.S
class Skin:
    def __init__(o,n):
        o.f=f=F.Face(n); P=np.load(f'face_{n}.npy'); q,_=L.pose(P,ref.turns(P)); o.q=q=q[:S]; o.nv=Q.normals(q); T=np.concatenate([L.H.faces[:,[0,1,2]],L.H.faces[:,[0,2,3]]]); T=T[(T<S).all(1)]; T=T[(q[T][:,:,2]>f.z(420)).all(1)&~h.EARS[T].any(1)]; import inner; bad=inner.SETS[0][1]|inner.SETS[1][1]|inner.SETS[2][1]; o.T=T[~bad[T].any(1)]
        a=q[o.T]; o.area=np.linalg.norm(np.cross(a[:,1]-a[:,0],a[:,2]-a[:,0]),axis=1); v=np.unique(o.T); o.tree=cKDTree(q[v]); o.sp,o.sn=q[v],o.nv[v]
    def px(o,p): f=o.f; y=f.h['eye']-(p[:,2]-f.z0)*f.k; return abs(p[:,0])*f.k,y,(p[:,1]-f.y0)*f.k+f.h['root'],np.interp(y,f._f,f._s)
    def roots(o,mask,count,rng):
        i=rng.choice(len(o.T),count*14,p=o.area/o.area.sum()); u=rng.random((len(i),2)); u=np.where(u.sum(1,keepdims=True)>1,1-u,u); w=np.c_[1-u.sum(1),u]; p=np.einsum('ik,ikj->ij',w,o.q[o.T[i]]); n=np.einsum('ik,ikj->ij',w,o.nv[o.T[i]]); n/=np.linalg.norm(n,axis=1,keepdims=True); m=mask(p,n,*o.px(p)); k=np.nonzero(rng.random(len(p))<m)[0][:count]; return p[k],n[k]
    def out(o,p,low):
        "keeps strands off the skin by at least low"
        s=p.shape[:-1]; _,k=o.tree.query(p.reshape(-1,3),k=4); n=o.sn[k].mean(1); n/=np.linalg.norm(n,axis=1,keepdims=True); g=((p.reshape(-1,3)-o.sp[k].mean(1))*n).sum(1).reshape(s); return p+np.maximum(low-g,0)[...,None]*n.reshape(p.shape)
def thick(count,m,rng,r=7e-5): return np.linspace(1,.4,m)**.8*r*rng.uniform(.8,1.25,(count,1))
def clumps(p,rng,n,pull=.8,at=None):
    "strands gather into locks towards their tips"
    c=rng.choice(len(p),n,replace=False); _,k=cKDTree(p[c,0]).query(p[:,0]); u=np.linspace(0,1,p.shape[1])[None,:,None]; t=p[c][k]-p[c,:1][k]+p[:,:1]*1; return p+(p[c][k]-p)*pull*u**1.3
def topknot(sk,rng,count=26000,length=.235):
    f=sk.f; lx,ly=np.array([(150,540),(178,556),(200,547),(215,545),(240,553),(290,563),(335,588),(370,606),(395,650),(420,660)],float).T
    fx,fy=np.array([(0,141),(10,133),(24,130),(45,132),(60,126),(75,120)],float).T
    def mask(p,n,x,y,X_,Y): a=np.interp(X_,lx,ly)-Y; b=np.interp(x,fx,fy)-y; return np.where(X_<215,np.clip(b/5,0,1),np.clip(a/7,0,1))*(y<215)
    root,nr=sk.roots(mask,count,rng); count=len(root); T=f.side(316,507)+[0,0,.0]; d=f.side(338,440)-T; d/=np.linalg.norm(d); e1,e2=X.frame(d); band=.0215
    rel=root-T; ang=np.arctan2(rel@e2,rel@e1)+rng.normal(0,.12,count); rad=np.sqrt(rng.random(count)); ring=np.stack([np.cos(ang),np.sin(ang)],1)*rad[:,None]; base=T-d*.014+(ring[:,:1]*e1+ring[:,1:]*e2)*band*1.1; top=T+d*.014+(ring[:,:1]*e1+ring[:,1:]*e2)*band*.95
    A=16; t=np.linspace(0,1,A)[None,:,None]; pa=root[:,None]*(1-t)+base[:,None]*t; ck=rng.choice(count,260,replace=False); _,cl=cKDTree(root[ck]).query(root); pa=pa+rng.normal(0,.0018,(260,3))[cl][:,None]*np.sin(t*np.pi); lift=(.0015+.007*rng.random(count)**1.5)[:,None]*np.sin(np.clip(t[0,:,0]*3,0,1)*np.pi/2)[None]+.0003
    for _ in range(4): pa=sk.out(pa,lift); pa[:,1:-1]=pa[:,1:-1]*.6+.2*(pa[:,:-2]+pa[:,2:]); pa[:,0]=root
    nl=150; lk=rng.integers(0,nl,count); la=rng.uniform(0,2*np.pi,nl); lr=np.sqrt(rng.random(nl)); L_=length*rng.uniform(.7,1.1,nl)
    v=d+(np.cos(la)*lr*.40)[:,None]*e1+(np.sin(la)*lr*.42)[:,None]*e2+np.array([0,.30,0]); v/=np.linalg.norm(v,axis=1,keepdims=True); B=34; cur=v[lk]+rng.normal(0,.05,(count,3)); ds=(L_[lk]*rng.uniform(.8,1.06,count)/(B-1))[:,None]; g=np.array([0,-.10,-1.]); p=top.copy(); o=[p]; st=rng.uniform(.050,.085,nl)[lk][:,None]
    for k in range(B-1): cur=cur+g*ds/st*np.clip(1.15+cur[:,2:3],.02,2.2); cur/=np.linalg.norm(cur,axis=1,keepdims=True); p=p+cur*ds; o.append(p)
    pb=np.stack(o,1); u=np.linspace(0,1,B)[None,:,None]; ph=rng.uniform(0,6.28,nl)[lk][:,None,None]; pb=pb+.006*np.clip(u*3,0,1)*(np.sin(u*11+ph)*e1+np.cos(u*10+ph)*np.array([0,.6,.6])); N=np.maximum(np.bincount(lk,minlength=nl),1); mid=np.stack([np.bincount(lk,pb[:,k,a],nl)/N for k in range(B) for a in range(3)],1).reshape(nl,B,3); off=rng.normal(0,1,(count,3)); off*=(rng.random((count,1))**.5)/np.linalg.norm(off,axis=1,keepdims=True); k=.92*np.clip(u*4,0,1); pb=pb*(1-k)+(mid[lk]+off[:,None]*.010*(1-.75*u))*k+np.cumsum(rng.normal(0,.00012,pb.shape),1); pb=sk.out(pb,np.full(pb.shape[:2],.004))
    H=np.concatenate([pa,pb],1); w=X.wrap(T,d,r=.0245,turns=5,h=.026); return H,thick(count,H.shape[1],rng),[w]
def crest(sk,rng,count=26000,tall=.068):
    "a mohawk: a strip from the brow's peak to the nape, standing up and swept a little back"
    def mask(p,n,x,y,X_,Y): w=np.interp(X_,[1000,1040,1110,1200,1250],[46,52,52,42,32]); front=134-np.interp(x,[0,20,52],[0,16,32]); return np.clip((w-x)/6,0,1)*np.where(X_<1110,np.clip((front-y)/4,0,1),1)*(Y<735)
    root,n=sk.roots(mask,count,rng); x,y,Xc,Y=sk.px(root); L_=tall*np.interp(Xc,[985,1010,1060,1150,1240],[.85,1.,1.05,1.,.8])*(1-.55*(x/52)**2)*rng.uniform(.72,1.08,len(root)); back=np.array([0,1,0.])
    d=n*[.25,1,1]+back*.45*np.clip(n[:,2:],0,1)+np.array([0,0,-.35])*np.clip(n[:,1:2],0,1); d[:,0]-=np.sign(root[:,0])*.02*x/46; d/=np.linalg.norm(d,axis=1,keepdims=True); d+=rng.normal(0,.11,d.shape); M=14; u=np.linspace(0,1,M)[None,:,None]; bend=(back*.30*np.clip(n[:,2:],0,1)+np.array([0,0,-.5])*np.clip(n[:,1:2],0,1))[:,None]
    H=root[:,None]+(d[:,None]*u+bend*u**2)*L_[:,None,None]; H=clumps(H,rng,300,.86)+np.cumsum(rng.normal(0,.0002,H.shape),1); return H,thick(len(root),M,rng,8e-5),[]
def beard(sk,rng,count=9000,long=.050,line=None):
    ln=line or [(0,322),(26,330),(44,322),(66,322),(82,306),(100,284),(114,262)]; a,b=np.array(ln,float).T
    def mask(p,n,x,y,X_,Y): return np.clip((y-np.interp(x,a,b))/14,0,1)*(n[:,2]>-.80)*(X_<1540)*(Y<782)*np.interp(x,[0,60,110],[1,.5,.2])*np.clip((n[:,2]+.8)/.4,.15,1)
    root,n=sk.roots(mask,count,rng); x,y,Xc,Y=sk.px(root); L_=long*np.interp(x,[0,35,70,112],[1,.8,.36,.18])*rng.uniform(.55,1.15,len(root))*np.interp(y-np.interp(x,a,b),[0,25],[.45,1]); M=18; u=np.linspace(0,1,M)[None,:,None]; d=n*.55+np.array([0,0,-.8])+rng.normal(0,.16,n.shape); d/=np.linalg.norm(d,axis=1,keepdims=True); ph=rng.uniform(0,6.3,(len(root),1,1)); e=np.cross(d,[0,1,0.3]); e/=np.linalg.norm(e,axis=1,keepdims=True)
    H=root[:,None]+(d[:,None]*u+np.array([0,.05,-.55])*u**2)*L_[:,None,None]*.8+e[:,None]*np.sin(u*10*rng.uniform(.6,1.2,(len(root),1,1))+ph)*.0042*np.minimum(u*3,1); H=clumps(H,rng,520,.72); H=sk.out(H,np.clip(u[...,0]*.006,.0002,.003)*np.ones(H.shape[:2])); H[:,0]=root; return H,thick(len(root),M,rng,8e-5),[]
def stubble(sk,rng,count=5200,line=((0,322),(26,330),(44,322),(56,324),(66,300),(82,268),(95,240))):
    a,b=np.array(line,float).T; lo,hi=sk.f.h['cx'],0
    def mask(p,n,x,y,X_,Y): return np.clip((y-np.interp(x,a,b))/12,0,1)*(n[:,2]>-.8)*(X_<1100)*(Y<795)
    root,n=sk.roots(mask,count,rng); d=n*.6+np.array([0,.1,-.7])+rng.normal(0,.2,n.shape); d/=np.linalg.norm(d,axis=1,keepdims=True); u=np.linspace(0,1,5)[None,:,None]; H=root[:,None]+d[:,None]*u*(.0045*rng.uniform(.5,1.3,len(root)))[:,None,None]; return H,thick(len(root),5,rng,6e-5),[]
def make(n):
    sk=Skin(n); rng=np.random.default_rng(3); black=np.array([.012,.009,.008])
    H,r,parts={'m0':topknot,'m1':None,'m2':crest,'m3':beard}[n](sk,rng); col=black if n!='m3' else np.array([.36,.33,.29])
    if n=='m2': H2,r2,_=stubble(sk,rng); pad=np.repeat(np.linspace(0,1,H.shape[1])[None,:,None],1,0); i=np.linspace(0,4,H.shape[1]); k=np.minimum(i.astype(int),3); H2=H2[:,k]*(1-(i-k))[None,:,None]+H2[:,k+1]*(i-k)[None,:,None]; H=np.r_[H,H2]; r=np.r_[r,np.linspace(1,.5,H.shape[1])*6e-5*np.ones((len(H2),1))]
    np.savez(f'hair_{n}.npz',hair=H.astype('f4'),hairr=r.astype('f4'),haircol=col,**{f'part{i}':np.array(p,dtype=object) for i,p in enumerate(parts)}); print(n,H.shape)
if __name__=='__main__':
    for n in sys.argv[1:]: make(n)
