from design import *; from ears import *
def unit(a): return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-9)
def nose_mask(G):
    Y=G['Y'];r=np.abs(Y[:,0]); V=G['V']; ax=np.abs(V[:,0])
    # the pad: tip of the pawn's nose, from the top of the tip to under it, out to the wings
    o=V[np.argmin(np.where(G['near']&(ax<.1)&(V[:,2]<-1.5)&(V[:,2]>-4),V[:,1],9)),2]+2.75; top=ss(-2.30,-2.55,V[:,2]-o+ax*.10); bot=ss(-4.45,-4.1,V[:,2]-o); side=ss(1.45,1.15,ax); fr=ss(-2.0,-2.5,V[:,1])
    return top*bot*side*np.maximum(fr,G['ins']*(V[:,1]<-1.2))*G['near']
def fields(G,sex):
    """per point: fur length (cm), the way it lies, how bare"""
    Y,V,T=G['Y'],G['V'],G['T']; N=vnorm(Y,T); w=sex=='CreatorFemale'; ax=np.abs(V[:,0]); x,y,z=V.T
    nose=np.array([0,G['ny']-1.2,G['nz']+1.0]); d=unit(Y-nose)
    d=unit(d*[1.0,1.35,1]+np.array([0,.55,-.12]))
    down=ss(-6,-12,z)[:,None]*ss(1.,4.,y)[:,None]; down=np.maximum(down,ss(-10.5,-13,z)[:,None]); d=unit(d*(1-down)+down*np.array([0,-.05,-1.]))
    crown=ss(6.5,9,z)*ss(3,9,y); d=unit(d+crown[:,None]*[0,.5,-.6])
    back=ss(9,13,y)[:,None]*ss(-13,-9,z)[:,None]; d=unit(d*(1-back)+back*[0,.12,-1])
    d=unit(d-(d*N).sum(1)[:,None]*N)
    hr=np.hypot(Y[:,0],(Y[:,1]-3)); 
    L=.20+.32*ss(-2.4,1.5,y)
    cheek=ss(3.8,6.2,np.abs(Y[:,0]))*ss(1.0,-1.5,z)*ss(-9.5,-6,z)*ss(.5,4,y)*ss(9,6,y); L=L+cheek*(3.3 if w else 4.4)
    if KIN=='fox': L=L-cheek*(3.3 if w else 4.4); cheek=cheek*ss(-8.5,-3.8,z); L=L+cheek*(3.3 if w else 4.4)     # a fox's ruff is widest beside the eyes and narrows to the chin
    L=L+ss(3,7,z)*(.5 if w else .8)+ss(5,9,y)*ss(-10,-4,z)*(.5 if w else 1.2); thr=ss(-7,-10,z)*ss(-24,-13,z); L=L+thr*(2.0 if w else 3.9)
    L=L+ss(8,11,y)*ss(-15,-9,z)*ss(1,-4,z)*(1.7 if w else 3.2)
    if KIN=='wolf': L=L*1.25+cheek*(1.6 if w else 2.2)+thr*(1.2 if w else 2.2)
    if KIN=='fox': L=L*1.1+cheek*(1.7 if w else 2.4)+thr*(1.4 if w else 2.0)
    L=np.where(z<-20,.45 if w else .9,L)
    eye=ss(1.0,2.0,G['er']); L=L*(.25+.75*eye)
    nm=nose_mask(G); K=list(G['D']['body_keys'])
    lipn=np.array([]); lo,up=G['seal']; s=np.r_[lo,up]
    dl=cKDTree(Y[s]).query(Y)[0]
    vis=np.load('vis_'+sex+'.npy')
    eyes_=ss(2.9,2.4,G['er'])*(z>-2.2)*(y<4); far_=1-eyes_*ss(1.10,1.22,G['er']/G['S']['eye'])      # the fold beyond the lids keeps its fur
    bare=np.clip(np.maximum.reduce([nm*1.3,G['nostril']*1.5,(vis<.12)*G['near']*1.0*(G['ear']==0)*far_,ss(.78,.67,G['er']/G['S']['eye']*1.06)]),0,1)
    nape=ss(7,11,y)*ss(-18,-8,z)*ss(4,0,z); lift=.10+.34*cheek+.28*thr+.30*nape
    return dict(L=L,d=d,N=N,bare=bare,nose=nm,cheek=cheek,thr=thr,lift=lift,dl=dl)
def sample(P,T,n,rng,w=None):
    A=np.linalg.norm(np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]]),axis=1)
    if w is not None: A=A*w[T].mean(1)
    k=np.searchsorted(np.cumsum(A)/A.sum(),rng.random(n)); k=np.minimum(k,len(T)-1); u=rng.random((n,2)); f=u.sum(1)>1; u[f]=1-u[f]; b=np.c_[1-u.sum(1),u]
    return k,b
def grow_fur(P,T,F,n,rng,pts=6,clump=.35,csize=.33,rough=.12):
    dens=(1-F['bare'])/np.maximum(F['L'],.15)**.3*F.get('w',1)
    k,b=sample(P,T,n,rng,dens); g=lambda q:(q[T[k]]*(b[...,None] if q.ndim>1 else b)).sum(1)
    root=g(P); d=unit(g(F['d'])); N=unit(g(F['N'])); L=g(F['L'])*rng.uniform(.65,1.15,n); keep=g(F['bare'])<.5
    lift=g(F['lift'])
    # locks: hairs lean to the same small random turn as their neighbours
    cs=csize; c=np.floor(root/cs).astype(np.int64); h=(c@np.array([73856093,19349663,83492791]))%(2**31); r2=np.random.default_rng(7).normal(size=(65536,3))[h%65536]
    side=np.cross(N,d); tilt=(r2[:,:1]*clump*.55+rng.normal(size=(n,1))*rough)
    dd=unit(d+side*tilt+N*(lift[:,None]+rng.uniform(0,.12,n)[:,None]))
    s=np.linspace(0,1,pts)[None,:,None]; grav=np.array([0,0,-1.])
    C=root[:,None]+dd[:,None]*L[:,None,None]*s+(d-dd)[:,None]*L[:,None,None]*.45*s**2+grav*(L[:,None,None]**1.6)*.10*s**2
    # tips of long hair draw together
    tipc=(c+.5)*cs+d*L[:,None]; pull=np.clip((L-.5)/1.5,0,.55)[:,None,None]*s**1.5; C=C*(1-pull*.5)+(tipc[:,None]+ (C-C[:,-1:]))*(pull*.5)
    return C[keep],L[keep],k[keep],b[keep]

def ball(G,sg):
    q=G['ye'][G['ye'][:,0]*sg>0]; R=(q[:,2].max()-q[:,2].min())/2*.93; return np.array([(q[:,0].min()+q[:,0].max())/2,q[:,1].min()+R*.86,(q[:,2].min()+q[:,2].max())/2]),np.array([R,R*.83,R])
def over_eye(G,Y,gap=None):
    "lids and the skin round them slide over the eyeball, never through it"
    Y=Y.copy(); vis=G['vis']; gap=gap or (.11 if KIN!='panther' else .10)
    for sg in(1,-1):
        m,r=ball(G,sg); p=(Y-m)/r; rho=np.linalg.norm(p,axis=1); lim=1+gap/r[0]
        k=G['near']&(rho<lim)&(rho>.55)&(p[:,1]<.35)&(vis>.045); w=ss(.55,.75,rho)[:,None]; Y=np.where(k[:,None],Y*(1-w)+w*(m+p/np.maximum(rho,1e-6)[:,None]*lim*r),Y)
    return Y
def eyeset(G,look):
    "the kin's eyes, fitted to where the pawn's own sit"
    import eyes
    return [eyes.build(m,r[0],np.radians(4*sg),look,KIN) for sg in(1,-1) for m,r in[ball(G,sg)]]
def eyeballs(G,iris=(.50,.40,.07),pupil=.30,size=1.0):
    "round balls with a cat's wide iris, fitted to where the pawn's own eyes sit"
    out=[]; g=G['ye']
    for sg in(1,-1):
        mid,r3=ball(G,sg); R=r3[0]
        n=96; th=np.linspace(0,np.pi,n)[:,None]*np.ones((1,n*2)); ph=np.linspace(0,2*np.pi,n*2,endpoint=False)[None]*np.ones((n,1))
        P=np.stack([np.sin(th)*np.cos(ph),-np.cos(th),np.sin(th)*np.sin(ph)],2)*R; cor=np.exp(-(th/.62)**4)*.055*R; P[...,1]-=cor; P[...,1]*=.83
        r=np.sin(th)*(th<1.5)+(th>=1.5)*2; a=ph; rng=np.random.default_rng(5); fib=np.zeros_like(a)
        for k in(23,41,67,97): fib+=np.sin(k*a+rng.uniform(0,6)+3*np.sin(r*9+k))*.25
        ir=.90; c=np.array(iris)[None,None]*(1+.35*fib[...,None]*ss(.25,.45,r)[...,None]); warm=ss(.52,.30,r)[...,None]; c=c*(1-warm)+np.array([.42,.22,.03])*(1+.2*fib[...,None])*warm
        c=c*(1-.93*ss(ir-.10,ir,r)[...,None]); scl=np.array([.32,.25,.20])*(1-.6*ss(1.0,.7,r)[...,None]); k=ss(ir,ir+.04,r)[...,None]; c=c*(1-k)+scl*k
        pu=ss(pupil+.02,pupil-.015,r)[...,None]; c=c*(1-pu)+.002*pu
        F=[[i*n*2+j,i*n*2+(j+1)%(n*2),(i+1)*n*2+(j+1)%(n*2),(i+1)*n*2+j] for i in range(n-1) for j in range(n*2)]
        yaw=np.radians(4*sg); Rz=np.array([[np.cos(yaw),-np.sin(yaw),0],[np.sin(yaw),np.cos(yaw),0],[0,0,1]]); out.append((P.reshape(-1,3)@Rz.T+mid,F,c.reshape(-1,3)))
    return out
