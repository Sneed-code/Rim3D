"""A woman's head the soft way: MakeHuman's own woman, moved towards how real people differ until she is nearest to the picture's measures (24 ways,
assets/people_faces), then the rest of the way by one smooth warp. What lies between the measured lines stays a real face's: SEX=f python3 soft.py f0 .."""
import os; os.environ["SEX"]="f"
import sys,glob,numpy as np,lab as L,ref,solve as Q,head as h,rails as RA,inner,faces as F,fitface as FF,folds
S=L.S; IDS=FF.IDS; B0=FF.BASE; EARS=h.EARS
def load(f):
    import gzip; d=np.zeros((L.NV,3)); a=np.array([l.split() for l in gzip.open(f,'rt') if l.strip() and l[0]!='#'],float); d[a[:,0].astype(int)]=a[:,1:]; return L.B.metres(d)
MODES=np.stack([Q.sym(load(f)[:S]) for f in sorted(glob.glob(L.R+'assets/people_faces/*.target.gz'))])
LOW=RA.path(IDS['low_top'],RA.CORNER,np.where(RA.LIPS,1,50.)); UP=RA.path(IDS['up_low'],RA.CORNER,np.where(RA.LIPS,1,50.))
def pairs(face):
    "(point, goal, how loosely mm)"
    m,r=face.rails(); o=[]; H=face.h
    def line(v,t,s):
        l=np.r_[0,np.cumsum(np.linalg.norm(np.diff(B0[v],axis=0),axis=1))]; g=RA.along(t,l/l[-1]); o.extend((int(i),a,s) for i,a in zip(v,g))
    if 'top' not in H: FF.hairline(face,m)
    for (a,b),t in m.items():
        s={('tip','subnas'):1.,('glab','tip'):1.,('subnas','up_low'):1.5,('low_top','chin'):1.5}.get((a,b),2.5); line(RA.path(IDS[a],IDS[b],RA.MID),t,s)
    line(RA.path(IDS['rid_in'],IDS['rid_out'],None),r['brow'],2.5); line(RA.border(True),r['upedge'],1.); line(RA.border(False),r['lowedge'],1.)
    # the mouth's line: a bow, not a slot, its corners a little in and tucked back
    w,ln,_=H['low'][-1]; ux=H['up'][0][2]; lx=H['low'][0][2]; w*=.95; c=(w,H['low'][-1][1]+.3,H['low'][-1][2]+3); BOW=H.get('bow',1.8); ln=H['low'][0][1]
    mid=lambda x0,e:[(0,ln+.55*BOW+e,x0),(w*.22,ln-.35*BOW+e,x0+1.5),(w*.5,ln-.45*BOW+e,x0+6),(w*.8,ln+.1*BOW+e*.5,x0+15),c]
    line(UP,[face.p(*q) for q in mid(ux,.35)],1.); line(LOW,[face.p(*q) for q in mid(lx,-.35)],1.)
    for v,t in FF.lidrails(face): line(v,t,.7)
    for k,a in face.marks().items():
        if k in IDS and k[:2]!='e_' and k not in('lid_up','lid_low','eye_in','eye_out','nose_side','tip_side','nostril','wing_top'): o.append((IDS[k],a,dict(wing=.8,chin_side=3,jaw=3,jaw_fr=3,under=4,cheek=4,fold=4,bone=3,temple=3).get(k,2.)))
    if 'skull' not in H:
        g=FF.plainskull(face)
        for k in('skull','skull_f'): o.append((IDS[k],g(np.array([IDS[k]]))[0],3.))
    d=RA.path(IDS['crown'],IDS['skull'],None); o.extend((int(i),a,3.) for i,a in zip(d,FF.plainskull(face)(d))); return o
LAM=1.5e-3
# what each has of MakeHuman's own sculpted noses and mouths, before the measures: a full nose and full lips are forms, not widths
NOSE={'nose-width1-incr':.5,'nose-width2-incr':.7,'nose-width3-incr':.6,'nose-point-width-incr':.8,'nose-flaring-incr':.9,'nose-nostrils-width-incr':.5,'nose-volume-incr':.3,'nose-nostrils-angle-up':.7,'nose-base-up':.3,'mouth-upperlip-volume-incr':.8,'mouth-lowerlip-volume-incr':.7,'mouth-upperlip-height-incr':.5,'mouth-lowerlip-height-incr':.4,'mouth-cupidsbow-incr':.4}
HAND=dict(f0={},f1={'nose-width1-incr':.6,'nose-point-width-incr':1.},f2={'nose-width1-incr':1.,'nose-width2-incr':1.,'nose-point-width-incr':1.2,'nose-volume-incr':.6},f3={'nose-width1-incr':.7,'nose-width2-incr':1.1,'nose-width3-incr':1.,'nose-point-width-incr':1.2,'nose-flaring-incr':1.,'nose-volume-incr':.6},f4={'nose-width1-incr':.1,'nose-width2-incr':.3,'nose-point-width-incr':.6,'nose-flaring-incr':.6})
def hand(n):
    d=np.zeros((L.NV,3))
    for t,w in {**NOSE,**HAND[n]}.items(): d+=L.H.target(t,w)
    return Q.sym(L.B.metres(d)[:S])
def simi(a,b,w):
    w=w/w.sum(); ca,cb=w@a,w@b; X=a-ca; k=(w[:,None]*X*(b-cb)).sum()/(w[:,None]*X*X).sum(); return k,cb-k*ca    # size and place only: heads stand upright
def head(face,ridge=.6,show=True):
    o=pairs(face); i=np.array([a for a,_,_ in o]); g=np.array([b for _,b,_ in o]); s=np.array([c for *_,c in o])/1000; seen=np.array([p[2]>face.z(face.h['brow'][1][1]+0)-.12 for p in g]); 
    c=np.zeros(len(MODES)); BH=B0+hand(face.name); w=1/(s+.002)**2; f=g[:,2]<face.z(face.h['brow'][1][1]-25)
    for _ in range(6):
        P=BH+np.tensordot(c,MODES,1); k,t=simi(P[i],g,w*f); X=(k*MODES[:,i]).reshape(len(c),-1).T; y=(g-t-k*BH[i]).ravel(); W=np.repeat(np.sqrt(w*f),3)*.0035; c=np.linalg.solve((X*W[:,None]).T@(X*W[:,None])/1e-5+ridge*25*np.eye(len(c)),(X*W[:,None]).T@(y*W)/1e-5); c=np.clip(c,-1.6,1.6)
    P=k*(BH+np.tensordot(c,MODES,1))+t; r=np.linalg.norm(P[i]-g,axis=1)*1000
    if show: print(face.name,'ways',np.round(c,1),'size',round(k,3),'left mm',round(r[f].mean(),2))
    # the rest: one smooth warp, both halves alike
    a=np.r_[P[i],P[i]*[-1,1,1]]; d=g-P[i]; b=np.r_[d,d*[-1,1,1]]; e=np.r_[s,s]; _,u=np.unique(np.round(a,5),axis=0,return_index=True); a,b,e=a[u],b[u],e[u]; n=len(a)
    KER=lambda x:np.linalg.norm(x[:,None]-a[None],axis=2)**3*1e3; K=KER(a); T=np.c_[np.ones(n),a]; A=np.block([[K+np.diag((e*1e3)**2*LAM),T],[T.T,np.zeros((4,4))]]); sol=np.linalg.solve(A,np.r_[b,np.zeros((4,3))])
    q=P+KER(P)@sol[:n]+np.c_[np.ones(S),P]@sol[n:]; r2=np.linalg.norm(q[i]-g,axis=1)*1000; 
    if show: print('   after the warp',round(r2.mean(),2),'worst',round(r2.max(),1))
    return Q.sym(q-P)+P
def onto(P,face):
    "P: figure with this head's ears and neck already fitted (face_<n>, the first way) -> the soft head on it"
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; import nose; n=nose.full(head(face),face)
    w=np.clip((B0[:,2]-FF._dz-.690)/.045,0,1); w=w*w*(3-2*w)*(np.abs(RA.p0[:,0])<.14); w=np.where(B0[:,2]-FF._dz>.76,1.*(np.abs(RA.p0[:,0])<.14),w)
    e=EARS.astype(float); ring=e.copy()
    for _ in range(5): ring=np.maximum(ring,L.H.smooth(ring,1)*1.0)
    # near the ears the skin goes over into the ear as it was fitted
    root=np.linalg.norm; from scipy.spatial import cKDTree as KT
    d=KT(q[EARS]).query(q)[0]; u=np.clip(d/.022,0,1); u=u*u*(3-2*u); w=w*np.where(EARS,0,u)*np.clip((face.y(face.h['root']+12)-q[:,1])/.035,0,1); D=(n-q)*w[:,None]; return q,A,D
def nostrils(P,face):
    "the wings' fold to the cheek laid soft, a hollow under each wing's arch"
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; o=q.copy(); g=face.h['wing'][0]/22.4; row=face.h['eye']-(q[:,2]-face.z0)*face.k; b=row-face.h['wing'][1]+224; X=abs(q[:,0])*face.k/g; fr=(~EARS)*(q[:,1]<face.y(face.h['root']-80)); import nose; free=fr*(~nose.HOLE)
    w=np.exp(-((X-20)/4.5)**2-((b-218)/10)**2)*free
    for _ in range(6): q=q+.6*(L.H.smooth(q,1)-q)*w[:,None]
    n=Q.normals(q); d=np.exp(-(((X-12)+.5*(b-223.5))/4.6)**2-((b-223.5)/2.9)**2)*free; q=q+np.array([0,.0036,.0006])*d[:,None]; ball=np.exp(-((X-19)/4.)**2-((b-219)/5.5)**2)*free; q=q+n*(.0012*ball)[:,None]
    P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],Q.sym(q-o)); return P
def shut(P,over=.0004):
    "no gap left between the lips anywhere: where the upper lip's edge stands over the lower one's, both go half way, and the lips with them"
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; D=np.zeros((S,3)); lu,ll=np.array(UP),np.array(LOW); par=lambda v:(lambda c:c/c[-1])(np.r_[0,np.cumsum(np.linalg.norm(np.diff(q[v],axis=0),axis=1))])
    zu=np.interp(par(ll),par(lu),q[lu,2]); zl=np.interp(par(lu),par(ll),q[ll,2]); gu=np.maximum(q[lu,2]-zl+over,0)/2; gl=np.maximum(zu-q[ll,2]+over,0)/2
    gu[0]=gu[0]; gu[-1]=gl[-1]=0
    X=abs(q[:,0]); line=np.interp(X,np.sort(q[lu,0]),q[lu[np.argsort(q[lu,0])],2]); near=(np.abs(q[:,2]-line)<.02)&(X<abs(q[lu,0]).max()+.004)&(~EARS)
    from scipy.spatial import cKDTree as KT
    for v,g,sg in((lu,gu,-1),(ll,gl,1)):
        d,i=KT(q[v]).query(np.c_[X,q[:,1:]]); other=KT(q[ll if sg<0 else lu]).query(np.c_[X,q[:,1:]])[0]; mine=near&(d<=other); D[:,2]+=sg*np.where(mine,g[i]*np.exp(-(d/.004)**2),0)
    print('   lips apart, mm',round(float(max(gu.max(),gl.max())*2000),2)); P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],Q.sym(D)); return P
if __name__=='__main__':
    B=np.load('bodyf.npy')
    for n in sys.argv[1:]:
        f=F.Face(n); P=np.load(f'face_{n}.npy') if 0 else np.load(f'ears_{n}.npy'); q,A,D=onto(P,f); q1=q+D; q1=FF.outline(q1,f); P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],Q.sym(q1-q)); P=folds.woman(P,n); P=nostrils(P,f); import own,keel; P=own.shape(P,n); P=keel.round_(P,n); P=shut(shut(P)); np.save(f'face_{n}.npy',P); q2,_=L.pose(P,ref.turns(P)); L.clay(FF.jobs(q2,f,n)); FF.sheet(f,n,f'c_{n}.png'); FF.big(n,out=f'/tmp/z_{n}.png')
