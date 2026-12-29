"""The game's own expressions (assets/mh_faceshapes, one shape added on the other, as in the game) on the measured heads: does each eye shut and no more,
do the lips stay apart from one another and from the tusks. python3 express.py check n..   or   draw out.jpg n.."""
import sys,os,gzip,numpy as np,lab as L,ref,faces as F,fitface as FF,extras as X,show4,show,rails as RA,inner,solve as Q,carry as K
from scipy.spatial import cKDTree as KT
S=L.S
def shape(name):
    d=np.zeros((L.NV,3)); a=np.array([l.split() for l in open(L.R+f'assets/mh_faceshapes/{name}.target') if l.strip() and l[0]!='#'],float); d[a[:,0].astype(int)]=a[:,1:]; return L.B.metres(d)
LR=lambda **k:{n+s:v for n,v in k.items() for s in('Left','Right')}
MIX=dict(
 anger={**LR(browDown=1.,noseSneer=.7,eyeSquint=.5,mouthUpperUp=.45,mouthLowerDown=.35,mouthFrown=.3),'jawOpen':.12},
 pain={**LR(browDown=.6,eyeSquint=.5,eyeBlink=.55,cheekSquint=.8,mouthStretch=.7,mouthUpperUp=.5,mouthLowerDown=.6),'browInnerUp':.6,'jawOpen':.22},
 talk={'jawOpen':.30,'mouthFunnel':.35,**LR(mouthLowerDown=.2)},
 shout={'jawOpen':.95,**LR(browDown=.8,mouthStretch=.4,mouthUpperUp=.45,mouthLowerDown=.5,noseSneer=.4)},
 blink=LR(eyeBlink=1.))
_c={}
def sh(n):
    if n not in _c: _c[n]=shape(n)
    return _c[n]
UPL,LOL=FF.LIDS
def gap(q): 
    "how far the eye stands open: the lower lid's edge to the upper one's, by place along the eye"
    u,l=q[UPL],q[LOL]; t=lambda c:(lambda a:a/a[-1])(np.r_[0,np.cumsum(np.linalg.norm(np.diff(c[:,[0,2]],axis=0),axis=1))]); g=np.linspace(.12,.88,17); return np.interp(g,t(u),u[:,2])-np.interp(g,t(l),l[:,2])
def lidshare(P):
    "how much of the blink shape shuts this face's eye"
    B=L.base(ref.SEX)[:S]; d=(sh('eyeBlinkLeft')+sh('eyeBlinkRight'))[:S]; g0=gap(P[:S]); g1=gap(P[:S]+d); k=g0/np.maximum(g0-g1,1e-6); return float(np.percentile(k,60)),gap(B).max(),g0.max()
def mixed(P,m,lid): 
    P0=P; d=np.zeros((L.NV,3))
    for n,w in m.items(): d+=sh(n)*w
    P=P+d; b=m.get('eyeBlinkLeft',0)
    if b: P=P.copy(); P[:S]+=shut(P0)*b
    return P
def balls(P):
    "the eyeballs as they are drawn: middle and radius"
    import mh_eyes as ME; q,_=L.pose(P,ref.turns(P)); return [ME.ball(q,1),ME.ball(q,-1)]
def proud(q):
    "the eye pieces seen from the front: how far the furthest one stands in front of the skin or, in the open eye, of the ball (mm), and which"
    import eye_pieces as EP,mh_eyes as ME; p,f,uv=EP.on(q,L.base('f')); F_=np.array([a for a in L.H.faces if max(a)<S]); m=q[F_].mean(1); F_=F_[(np.linalg.norm(m-(q[13365]+q[13377])/2,axis=1)<.03)]; T=np.r_[F_[:,:3],F_[:,[0,2,3]]]; from pk import hit; c,R=ME.ball(q,1); o=[]
    for k in range(len(p)//2):
        y=hit(q,T,p[k,0],p[k,2]); d=R*R-(p[k,0]-c[0])**2-(p[k,2]-c[2])**2; ff=min(np.r_[y,c[1]-np.sqrt(d) if d>0 else 1.]); o.append((ff-p[k,1])*1e3)
    o=np.array(o); w=np.floor(uv[:len(o),0]).astype(int); return ' '.join('%s %.1f'%(n,o[w==i].max()) for i,n in enumerate(('wet','shadow','corner','lining')))
def shut(P,over=.0009):
    """What this face needs on top of the blink shape so that its eye is shut: the upper lid's edge comes down on the lower one, no further, and the lids
    lie over the ball. A shape of its own, worn as far as the eye is shut"""
    d=(sh('eyeBlinkLeft')+sh('eyeBlinkRight'))[:S]; q=P[:S]+d; o=q.copy(); near=np.zeros(S)
    for sg,(c,R) in zip((1,-1),balls(P)):
        u,l=(UPL,LOL) if P[UPL[len(UPL)//2],0]*sg>0 else (Q.MIR[UPL],Q.MIR[LOL]); t=lambda a:(lambda v:v/v[-1])(np.r_[0,np.cumsum(np.linalg.norm(np.diff(P[a][:,[0,2]],axis=0),axis=1))]); meet=np.stack([np.interp(t(u),t(l),q[l,k]) for k in range(3)],1); mv=meet-q[u]; mv[:,2]+=.0002
        side=np.nonzero((P[:S,0]*sg>0)&(np.linalg.norm(P[:S]-c,axis=1)<R+.022)&(P[:S,1]<c[1]+.004))[0]; dist,k=KT(P[u]).query(P[side]); lowd=KT(P[l]).query(P[side])[0]; up=dist<=lowd; w=np.where(up,np.exp(-(dist/.006)**2),0); q[side]+=mv[k]*w[:,None]
        for _ in range(3):
            r=q[side]-c; rr=np.linalg.norm(r,axis=1); edge=np.minimum(dist,lowd); fall=np.clip(1-(edge-.007)/.008,0,1); push=np.maximum(R*1.02+over-rr,0)*(r[:,1]<.001)*fall; q[side]+=r/rr[:,None]*push[:,None]
    e=q-o; return .5*(e+e[Q.MIR]*[-1,1,1])
def person(n): return K.carry(show4.uneven(np.load(f'face_{n}.npy'),n),L.base(ref.SEX))
LU=RA.path(FF.IDS['up_low'],RA.CORNER,np.where(RA.LIPS,1,50.)); LD=RA.path(FF.IDS['low_top'],RA.CORNER,np.where(RA.LIPS,1,50.))
def tusk(q,n,P0q):
    "tusks go where the lip's skin at their root goes"
    if ref.SEX=='f': return None
    f=F.Face(n); T={k:v for k,v in show4.TUSK[n].items()}
    for k in('line','small'):
        if T.get(k) and len(T[k])==4: a=np.array(T[k][0]); T[k]=[tuple(a+[-2,17,13])]+T[k]
    t=X.tusks(at=f.p,**T); p=t['p']; side=np.sign(p[:,0]); sk=np.nonzero(RA.LIPS&(P0q[:S,2]<P0q[LD[0],2]+.02))[0]
    # one root for each tusk: the lower lip where it stands
    import scipy.sparse.csgraph as G,scipy.sparse as sp; e=np.concatenate([np.array([(a[i],a[(i+1)%len(a)]) for i in range(len(a))]) for a in t['faces']]); c=G.connected_components(sp.coo_matrix((np.ones(len(e)),(e[:,0],e[:,1])),(len(p),len(p))),False)[1]; o=p.copy()
    lo=sk[Q.normals(P0q[:S])[sk,1]<.2]
    for i in range(c.max()+1): k=c==i; r=p[k][:60].mean(0); j=lo[np.argsort(np.linalg.norm(P0q[lo]-r,axis=1))[:8]]; o[k]+=(q[j]-P0q[j]).mean(0)
    t['p']=o; return t
def inside(t,q):
    "deepest point of the tusks' outer part under the skin, mm"
    v=np.nonzero(q[:S,1]<q[LD[0],1]+.09)[0]; n=Q.normals(q[:S]); p=t['p']; d,i=KT(q[v]).query(p); s=((p-q[v][i])*n[v][i]).sum(1); return s,d
if __name__=='__main__' and sys.argv[1]=='check':
    for n in sys.argv[2:]:
        P=person(n); q0,_=L.pose(P,ref.turns(P)); k,b,g=lidshare(P); print(f'{n}: eye open {g*1000:.1f} mm (plain body {b*1000:.1f}), blink x{k:.2f}'); print('          open:',proud(q0)); r0=None if ref.SEX=='f' else inside(tusk(q0,n,q0),q0)
        for m,w in MIX.items():
            q,_=L.pose(mixed(P,w,k),ref.turns(P)); a=gap(q)*1000; lu,ll=q[LU],q[LD]; j=KT(ll[:,[0]]).query(lu[:,[0]])[1]; ap=(lu[:,2]-ll[j,2])*1000; tx=''
            if r0: s,d=inside(tusk(q,n,q0),q); worse=np.minimum(s-r0[0],0)*(s<0)*(d<.02); tx=f' tusks deeper by {-worse.min()*1000:.1f} mm'
            print('          pieces proud of skin and ball, mm:',proud(q)) if m=='blink' else None; print(f'   {m:6} lids {a.min():5.1f}..{a.max():4.1f}  lips cross {max(-ap[:-3].min(),0):.1f} open {ap.max():.0f}{tx}')
def one(n,m):
    P=person(n); k=lidshare(P)[0]; q0,_=L.pose(P,ref.turns(P)); R=K.stiff(mixed(P,MIX[m],k),P) if m else P; q,_=L.pose(R,ref.turns(P)); W=ref.SEX=='f'; f=F.Face(n)
    kw=dict(iris=(.21,.092,.007),white=(.24,.19,.145),ir_=.42,pupil=.21,lid=.9,spark=True,coat=.06) if W else dict(iris=(.24,.098,.007),white=(.24,.18,.13),ir_=.56,pupil=.19,lid=.45,spark=True,coat=.08)
    kw=dict(iris=(.62,.27,.03),ir_=.43,pupil=.17); parts=[*X.eyes(q0,None,**kw),X.pieces(q,None)]; t=tusk(q,n,q0); parts+=[t] if t else []; parts+=K.teeth(q,None); z=np.load(f'hair_{n}.npz',allow_pickle=True) if os.path.exists(f'hair_{n}.npz') else {}; d={a:z[a] for a in z if a.startswith('hair')}; parts+=[z[a].item() for a in z if a.startswith('part')]
    if W: lh,lr=X.lashes(q); d.update(hair19=lh,hairr19=lr,haircol19=np.array([.006,.005,.004]))
    g=f'x_{n}_{m}'; np.savez(f'/tmp/{g}.npz',p=q[:S],faces=L.H.faces,uv=L.H.uv[L.H.uv_faces].reshape(-1,2),parts=len(parts),**{f'part{i}':np.array(v,dtype=object) for i,v in enumerate(parts)},**d)
    j=FF.jobs(q0,f,n)[0]; j={k:v for k,v in j.items() if k not in('p','sub')}; j['out']=f'/tmp/{g}.png'; j['view']=tuple(map(float,os.environ.get('VIEW','22,2').split(','))); show.render(g,[j],tex=f'/tmp/tex_{n}',samples=10,lights=[((-.95,.85,.75),44),((.95,.25,.45),9),((.5,.9,-.9),16)],sky=.24); return j['out']
if __name__=='__main__' and sys.argv[1]=='draw':
    for n in sys.argv[3:]:
        for m in (os.environ.get('ONLY') or ' '.join(MIX)).split(): one(n,m)
