"eyes, tusks, topknot and briefs on the posed figure"
import sys,json,numpy as np,lab as L,ref,solve as Q
sys.path.insert(0,'/home/user/rim3d/tools/races'); import parts as PT
from scipy.spatial import cKDTree
from scipy.optimize import least_squares
S=L.S; G=json.load(open('ext/mpfb2/src/mpfb/data/mesh_metadata/basemesh_vertex_groups.json')); 
def ids(name): return np.concatenate([np.arange(a,b+1) for a,b in G[name]]).astype(int)
def at(hw,Y,X): return np.array([hw/4/ref.SF,float(ref.sy(90+X/4.318)),float(ref.fz(Y/4))])
def eyes(P,P0,iris=(.36,.13,.022),scale=1.,white=(.46,.40,.35),ir_=.47,pupil=.165,lid=0.,spark=False,coat=1.):
    """the eyeballs as the game builds them (M_MH_Eye): a white ball with a dished iris, and over it a clear shell that bends the light; where they sit: mh_eyes.py"""
    import mh_eyes as ME; I=[];O=[]; rng=np.random.default_rng(4); st=PT.step
    n1,n2=150,192; u=np.r_[np.linspace(0,ir_*1.15,70),np.linspace(ir_*1.15,2.2,n1-70+1)[1:]][:,None]; v=np.linspace(0,2*np.pi,n2,endpoint=False)[None]; g=np.stack([np.sin(u)*np.cos(v),-np.cos(u)*np.ones_like(v),np.sin(u)*np.sin(v)],-1); a=(u*np.ones_like(v)); th=(v*np.ones_like(u))
    F=[(i*n2+j,i*n2+(j+1)%n2,(i+1)*n2+(j+1)%n2,(i+1)*n2+j) for i in range(n1-1) for j in range(n2)]
    fib=lambda k,sd:np.interp(th%(2*np.pi),np.linspace(0,2*np.pi,k+1),(lambda r:np.r_[r,r[0]])(np.random.default_rng(sd).random(k)))
    for side in(1,-1):
        c1,R=ME.ball(P,side); R*=scale; r=a/ir_
        dish=np.where(a<ir_,(np.cos(ir_)-.030-.055*np.clip(1-r,0,1))/np.cos(a),1-.012*np.exp(-((a-ir_)/.03)**2)); I.append((c1+g*(R*.992*dish)[...,None]).reshape(-1,3))
        bulge=1+.050*np.clip(1-(a/(ir_*1.12))**2,0,1); O.append((c1+g*(R*bulge)[...,None]).reshape(-1,3))
    f1,f2,f3=fib(170,1),fib(61,2),fib(23,3); ray=.45*f1+.35*f2+.2*f3; col=np.array(iris)*(.45+1.25*ray*st(.30,.75,r))[...,None]; frill=.42+.10*(f2-.5); col=col*(1-.45*st(frill,frill-.06,r))[...,None]+np.array(iris)[[0,1,2]]*[1.1,.75,.4]*(np.exp(-((r-frill)/.06)**2)*.8)[...,None]
    col=col*(1-.80*st(.80,1.02,r))[...,None]; red=np.clip(st(.55,.9,abs(np.cos(th)))*st(ir_+.1,1.0,a),0,1)*(.35+.65*fib(90,5)**3); wh=np.array(white)*(1-.25*st(.7,1.2,a))[...,None]*(1-red[...,None]*[.05,.38,.40]); k=st(.97,1.10,r)[...,None]; col=col*(1-k)+wh*k; col=col*st(pupil/ir_-.05,pupil/ir_+.03,r)[...,None]
    n=len(I[0]); two=lambda f:f+[tuple(i+n for i in q) for q in f]; col=np.clip(col.reshape(-1,3),.001,1)
    return dict(mat='eye',p=np.r_[I[0],I[1]],faces=two(F),col=np.r_[col,col],rough=.55,coat=0),dict(mat='cornea',p=np.r_[O[0],O[1]],faces=two([f[::-1] for f in F]),col=np.ones((2*n,3)),rough=.0)
def pieces(P,P0):
    "the wet line, the lid's shadow and the corner by the nose (tools/makehuman/eye_pieces.py), drawn as M_MH_EyePieces does"
    import eye_pieces as EP; plain=L.base('f'); p,f,uv=EP.on(P,plain); look=EP.look(uv); return dict(mat='pieces',p=p,faces=f,col=look[:,:3],alpha=look[:,3],gloss=look[:,4],sub=1)
def lashes(P,up=130,low=60,seed=3,length=.0085):
    "single hairs along the lids' edges, longer to the outside -> strands, radii"
    import fitface as FF; rng=np.random.default_rng(seed); O=[];R=[]
    for sg in(1,-1):
        for v,n,L_,dz in((FF.LIDS[0],up,length,1.),(FF.LIDS[1],low,length*.5,-.55)):
            v=v if sg>0 else Q.MIR[v]; e=P[v]; l=np.r_[0,np.cumsum(np.linalg.norm(np.diff(e,axis=0),axis=1))]; t=np.sort(rng.random(n)*.93+.05); p=np.stack([np.interp(t*l[-1],l,e[:,k]) for k in range(3)],1); p[:,1]-=.0006
            out=np.clip((t-.25)/.75,-.3,1); d=np.c_[sg*(.75*out),-np.ones(n)*.85,dz*.18*np.ones(n)]+rng.normal(0,.09,(n,3)); d/=np.linalg.norm(d,axis=1)[:,None]; le=L_*(.55+.55*np.clip(t*1.25,0,1))*rng.uniform(.8,1.1,n)*(1-.4*(t>.95)); u=np.linspace(0,1,8)[None,:,None]
            O.append(p[:,None]+d[:,None]*le[:,None,None]*u+np.array([0,0,dz])*le[:,None,None]*.62*u**2.2); R.append(np.linspace(1,.15,8)[None]*8.5e-5*np.ones((n,1)))
    return np.concatenate(O),np.concatenate(R)
BIG=[(110,735,235),(168,738,168),(210,662,128),(176,585,150)]; SMALL=[(98,705,190),(103,690,150),(104,672,138),(95,645,146)]
def tusks(line=BIG,small=SMALL,r=.0092,rs=.0036,chip=(0,0),seed=4,short=(1,.94),at=at,ivory=(.60,.44,.28),root=(.36,.20,.10)):
    p,F,col=[],[],[]
    for ln,rad,kind in((line,r,0),(small,rs,1)):
        if ln is None: continue
        for si,side in enumerate((1.,-1.)):
            q=np.array(ln,float); q=q[0]+(q-q[0])*np.array([1,short[si],1]); path=PT.bezier([at(*v)*[side,1,1] for v in q],44); t=np.linspace(0,1,44); 
            size=rad*np.clip(1-t**2.1,.0,1)**.62*(1+.03*PT.wobble(t*12,seed+si))+.0004
            pp,f,uv,a=PT.tube(path,np.tile([side,0,0],(44,1)),size[:,None]*(1+.03*np.cos(3*np.linspace(0,6.283,20,endpoint=False))),size*1.12,20)
            stain=1-PT.step(.12,.62,t+.06*PT.wobble(t*20,seed+si)); tone=np.array(ivory)*(1-stain[:,None])+np.array(root)*stain[:,None]; tone=tone*(.92+.12*PT.wobble(t*32,seed+9+si))[:,None]; tone+=PT.step(.75,1,t)[:,None]*[.10,.12,.12]
            c=np.repeat(tone,20,0).reshape(44,20,3)*(1+.12*PT.wobble(np.add.outer(t*3,np.arange(20)*1.7),seed+5))[...,None]; n=sum(map(len,p)); p.append(pp); F+=[tuple(i+n for i in g) for g in f]; col.append(np.r_[c.reshape(-1,3),tone[-1:]])
    return dict(mat='tusk',p=np.concatenate(p),faces=F,col=np.clip(np.concatenate(col),0,1),rough=.4,grain=900,coat=.1)
def frame(d):
    s=np.cross(d,[1,0,0]); s/=np.linalg.norm(s); return np.array([1.,0,0]),s
def topknot(f,count=24000,seed=3,tie=(552,222),axis=(28,-62),length=.225,skin=None):
    """f: the figure by texel; roots in the strip over the crown, combed to the tie, bound, then falling away behind"""
    import hide; rng=np.random.default_rng(seed); w=np.clip(hide.scalpline(f)-.15,0,1)*(f.F[:,1]<150)*(f.s.ears<.2)*(f.s.on_head>.3); i=rng.choice(len(w),count,p=w/w.sum()); root=f.p[i].astype(float); nr=f.n[i]
    mm=lambda X,Y:np.array([0,float(ref.sy(90+X/4.318)),float(ref.sz(Y/4.32))]); T=mm(*tie); T1=mm(tie[0]+axis[0],tie[1]+axis[1]); d=(T1-T)/np.linalg.norm(T1-T); e1,e2=frame(d)
    ok=np.nonzero((f.F[:,1]<190))[0][::9]; tr=cKDTree(f.p[ok]); sp,sn=f.p[ok],f.n[ok]
    rel=root-T; ang=np.arctan2(rel@e2,rel@e1)+rng.normal(0,.15,count); rad=np.sqrt(rng.random(count)); ring=np.stack([np.cos(ang),np.sin(ang)],1)*rad[:,None]
    band=.0195; base=T-d*.016+(ring[:,:1]*e1+ring[:,1:]*e2)*band*1.15; top=T+d*.016+(ring[:,:1]*e1+ring[:,1:]*e2)*band*.95
    A=16; t=np.linspace(0,1,A)[None,:,None]; lift=.0012+.006*rng.random(count)**1.4; pa=root[:,None]*(1-t)+base[:,None]*t
    clump=rng.integers(0,240,count); wob=rng.normal(0,.0016,(240,3))[clump]; pa=pa+wob[:,None]*np.sin(t*np.pi)
    for _ in range(3):
        _,k=tr.query(pa.reshape(-1,3),k=4); n=sn[k].mean(1); n/=np.linalg.norm(n,axis=1,keepdims=True); g=((pa.reshape(-1,3)-sp[k].mean(1))*n).sum(1).reshape(count,A); need=lift[:,None]*np.sin(np.clip(t[0,:,0]*3,0,1)*np.pi/2)[None]+.0002; low=np.maximum(need-g,0); pa=pa+(low[...,None]*n.reshape(count,A,3))
        pa[:,1:-1]=pa[:,1:-1]*.6+.2*(pa[:,:-2]+pa[:,2:]); pa[:,0]=root
    # behind the tie: a fountain of locks
    nl=130; lk=rng.integers(0,nl,count); la=rng.uniform(0,2*np.pi,nl); lr=np.sqrt(rng.random(nl)); up=rng.uniform(.75,1.15,nl); L_=length*rng.uniform(.62,1.12,nl)
    ldir=d*1.*up[:,None]+(np.cos(la)*lr*.42)[:,None]*e1+(np.sin(la)*lr*.60)[:,None]*e2+np.array([0,.42,0]); ldir/=np.linalg.norm(ldir,axis=1,keepdims=True)
    B=34; s=np.linspace(0,1,B)[None,:]*(L_[lk]*rng.uniform(.8,1.06,count))[:,None]; dirn=ldir[lk]+rng.normal(0,.05,(count,3)); v=dirn; g=np.array([0,-.22,-1.]); p=top.copy(); out=[p]; ds=np.diff(s,axis=1); cur=v.copy(); stiff=rng.uniform(.045,.080,nl)[lk]
    for k in range(B-1):
        cur=cur+g*(ds[:,k]/stiff)[:,None]*np.clip(1.15+cur[:,2:3]*1,.02,2.2); cur/=np.linalg.norm(cur,axis=1,keepdims=True); p=p+cur*ds[:,k:k+1]; out.append(p)
    pb=np.stack(out,1); u=np.linspace(0,1,B)[None,:,None]; ph=rng.uniform(0,6.28,nl)[lk][:,None,None]; fr=(s[...,None]/.055)*2*np.pi*.5+ph; amp=.0085*np.clip(u*3,0,1); pb=pb+amp*(np.sin(fr)*e1+np.cos(fr*.9+1)*np.array([0,.6,.6]))
    off=rng.normal(0,1,(count,3)); off/=np.linalg.norm(off,axis=1,keepdims=True); off*=rng.random((count,1))**.5; mid=np.stack([np.bincount(lk,pb[:,k,a],nl)/np.maximum(np.bincount(lk,minlength=nl),1) for k in range(B) for a in range(3)],1).reshape(nl,B,3)
    pb=pb*(1-.75*np.clip(u*4,0,1))+(mid[lk]+off[:,None]*.0125*(1-.70*u))*.75*np.clip(u*4,0,1); pb+=np.cumsum(rng.normal(0,.00028,pb.shape),1)
    H=np.concatenate([pa,pb],1); m=H.shape[1]; r=np.linspace(1,.4,m)**.8*7e-5*rng.uniform(.8,1.25,(count,1)); return H,r,(T,d)
def wrap(T,d,r=.0232,turns=6,h=.030,seed=5):
    e1,e2=frame(d); a=np.linspace(0,2*np.pi*turns,turns*48+1); z=(np.linspace(-.5,.5,len(a))+.02*np.sin(a*1.3))*h; rr=r+.0016*np.sin(a*.7+1)-.0025*np.abs(z/h*2)**2; line=T+d*z[:,None]+(np.cos(a)*rr)[:,None]*e1+(np.sin(a)*rr)[:,None]*e2
    p,f,uv,_=PT.tube(line,np.tile(d,(len(a),1)),np.full(len(a),h/turns*.62)*(1+.12*PT.wobble(a*1.1,seed)),np.full(len(a),.0017),12); c=np.array([.23,.095,.035])*(1+.35*PT.wobble(np.repeat(a*2.2,12),seed+1))[:,None]*(.55+.45*np.abs(np.sin(np.tile(np.arange(12),len(a))/12*2*np.pi)))[:,None]**.0; c=np.r_[c,c[-1:]]; return dict(mat='leather',p=p,faces=f,col=np.clip(c,0,1),rough=.6,grain=700)
