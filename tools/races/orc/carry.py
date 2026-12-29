"""The base mesh's points that are not skin (eyeballs, lashes, teeth, tongue, what clothes and hair are measured on) carried along with a fitted skin:
eyeballs and teeth keep their form, the rest goes with the skin next to it. carry(P,sex) -> P with every helper in its place; the skin is not touched."""
import json,numpy as np,lab as L,inner
from scipy.spatial import cKDTree as KT
S=L.S; G=json.load(open(L.O+'ext/mpfb2/src/mpfb/data/mesh_metadata/basemesh_vertex_groups.json'))
def ids(n): return np.concatenate([np.arange(a,b+1) for a,b in G[n]]).astype(int)
def near(P,B,i,on,k=8):
    d,j=KT(B[on]).query(B[i],k=k); w=1/np.maximum(d,.0015)**2; w/=w.sum(1,keepdims=True); return ((P[on]-B[on])[j]*w[...,None]).sum(1)
def width(P,ring): return np.ptp(P[ring][:,0])
def carry(P,B,balls=None):
    P=P.copy(); inside=np.zeros(S,bool)
    for r,i in inner.SETS: inside|=i
    skin=np.nonzero(~inside)[0]; out=np.arange(S,13606); rest=np.r_[np.arange(13380,13606),np.arange(14598,19150)]; P[rest]=B[rest]+near(P,B,rest,skin)
    for sg,n in((1,'helper-l-eye'),(-1,'helper-r-eye')):
        e=ids(n); c=(B[e].max(0)+B[e].min(0))/2; 
        ring=np.nonzero(inner.SETS[0 if sg*B[inner.SETS[0][0].nonzero()[0]][:,0].mean()>0 else 1][0])[0]
        R=np.ptp(B[e][:,0])/2; w=P[ring]; m=(w.max(0)+w.min(0))/2; d2=(w[:,0]-m[0])**2+(w[:,2]-m[2])**2; c1=np.array([m[0]+sg*.0009,(w[:,1]+np.sqrt(np.maximum(R*R-d2,0))).max()-.0004,m[2]]); P[e]=B[e]+c1-c       # as extras.eyes draws it
    ring=np.nonzero(inner.SETS[2][0])[0]; mid=ring[abs(B[ring][:,0])<.008]; z=np.median(B[mid][:,2]); lipU=np.nonzero(inner.RA.LIPS&(abs(B[:S,0])<.010)&(B[:S,2]>z+.0005))[0]; lipL=np.nonzero(inner.RA.LIPS&(abs(B[:S,0])<.010)&(B[:S,2]<z-.0005))[0]
    k=np.clip(width(P,ring)/width(B,ring),.9,1.3)
    for names,lip in((('helper-upper-teeth',),lipU),(('helper-lower-teeth','helper-tongue'),lipL)):
        d=(P[mid]-B[mid]).mean(0)*[0,1,1]; dl=(P[lip]-B[lip]).mean(0); a=np.concatenate([ids(n) for n in names]); b=ids(names[0]); back=B[b][:,1].max(); front=B[b][:,1].min(); q=B[a].copy(); cut=B[mid][:,2].mean()+d[2]+(-.0015 if lip is lipL else .0008)
        q[:,0]*=k; q[:,1]+=dl[1]; q[:,2]+=d[2]; P[a]=q
    return P
def stiff(P,Q0):
    "teeth and tongue move in one piece: some of their points have no share in the jaw's shape (mh_mouth.py does this in the game)"
    P=P.copy()
    for n in('helper-lower-teeth','helper-tongue','helper-upper-teeth'):
        i=ids(n); d=P[i]-Q0[i]; l=np.linalg.norm(d,axis=1); P[i]=Q0[i]+d[l>=.6*l.max()].mean(0)
    return P
def teeth(P,B,n=14):
    "for pictures only: single teeth stood along the helpers' arcs, and the tongue -> parts"
    import extras as X; ps=[]; F=[]; col=[]; N=0; rng=np.random.default_rng(3)
    for nm,up in(('helper-upper-teeth',1),('helper-lower-teeth',-1)):
        q=P[ids(nm)]; z0=q[:,2].min() if up>0 else q[:,2].max(); a=np.linspace(-1,1,n*2+1)[1::2]; hw=np.ptp(q[:,0])/2; yb,yf=q[:,1].max(),q[:,1].min(); th=a*np.pi/2; cx=hw*.92*np.sin(th); cy=yb+(yf-yb)*np.cos(th)+.003; tx=np.gradient(cx); ty=np.gradient(cy); l=np.hypot(tx,ty)
        for i in range(n):
            m=abs(i-(n-1)/2); w=l[i]*.52*(1.0 if m<1 or m>3 else .86 if m<3 else 1); h=(.0105 if up>0 else .0095)*(1.0 if m<1 else .9 if m<2 else 1.12 if m<3 else .85); dep=.0036 if m<3 else .005
            u,v=np.meshgrid(np.linspace(0,np.pi,13),np.linspace(0,2*np.pi,20,endpoint=False),indexing='ij'); sq=lambda c,e:np.sign(c)*abs(c)**e; s_=np.stack([sq(np.sin(u),.45)*sq(np.cos(v),.6),sq(np.sin(u),.6)*sq(np.sin(v),.8),sq(np.cos(u),.6)],-1).reshape(-1,3)
            T=np.array([tx[i],ty[i],0])/l[i]; O=np.array([T[1],-T[0],0]); t=s_[:,2]; p=np.array([cx[i],cy[i],z0+up*(h*.95)])+np.outer(s_[:,0]*w*(1-.16*(t*up*.5+.5)),T)+np.outer(s_[:,1]*dep*(.55+.45*(t*up*.5+.5)),O)+np.outer(t*h+rng.normal(0,.0003),[0,0,1]); g=(t*up*.5+.5)[:,None]; c=np.array([.52,.40,.24])*(1-g**3)+np.array([.30,.17,.08])*g**3; c=c*rng.uniform(.88,1.05)
            ps.append(p); col.append(c); F+=[(N+a_*20+b,N+a_*20+(b+1)%20,N+(a_+1)*20+(b+1)%20,N+(a_+1)*20+b) for a_ in range(12) for b in range(20)]; N+=len(p)
        # the gum
    te=dict(mat='tusk',p=np.concatenate(ps),faces=F,col=np.concatenate(col),rough=.4,grain=900,coat=.1)
    t=P[ids('helper-tongue')]; c=(t.max(0)+t.min(0))/2; r=np.ptp(t,0)/2*[1.0,1.,.75]; u,v=np.meshgrid(np.linspace(0,np.pi,30),np.linspace(0,2*np.pi,40,endpoint=False),indexing='ij'); s_=np.stack([np.sin(u)*np.cos(v),np.cos(u),np.sin(u)*np.sin(v)],-1).reshape(-1,3); p=c+s_*r-[0,0,.002]; p[:,2]-=.0022*np.exp(-(p[:,0]/.003)**2)*(s_[:,2]>0)
    F=[(a_*40+b,a_*40+(b+1)%40,(a_+1)*40+(b+1)%40,(a_+1)*40+b) for a_ in range(29) for b in range(40)]; return [te,dict(mat='tusk',p=p,faces=F,col=np.tile([.20,.055,.05],(len(p),1)),rough=.5,grain=900,coat=.1)]
if __name__=='__main__':
    import sys,ref
    B=L.base(ref.SEX)
    for n in sys.argv[1:]:
        P=carry(np.load(f'face_{n}.npy'),B)
        for a in('helper-l-eye','helper-upper-teeth','helper-lower-teeth','helper-tongue'): i=ids(a); print(n,a,((P[i]-B[i]).mean(0)*1000).round(1),'size x',(np.ptp(P[i],0)/np.ptp(B[i],0)).round(2))
