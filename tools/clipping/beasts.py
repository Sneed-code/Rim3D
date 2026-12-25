"""People on animals and in their jaws: python3 beasts.py ride|jaw. Poses as the game makes them (FMakeHumanSeatNode, Thrown), then the rule."""
import sys, json, os
from model import *
from check import *
from pose import fk
MODELS=os.environ.get('CLIP_MODELS','/mnt/project-files/uqvyde/models')
def least(a,b): v=np.cross(a,b); c=max(-.9999,a@b); K=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]]); return np.eye(3)+K+K@K/(1+c)
def seated(b,s,n,f,hip,feet,ahead,up):
    """The seat node: hips on the saddle, two-bone legs to the treads, the rest as clip n has it at frame f."""
    if (id(b),n) not in _r: _r[id(b),n]=Retarget(b,Clip(n))
    D_,X=_r[id(b),n].at(f); ah=ahead/np.linalg.norm(ahead); f0=D_[I['pelvis']]@[0,-1,0]; f0[2]=0; f0/=np.linalg.norm(f0); D_=least(f0,ah)@D_; X=fk(b,D_,X[I['pelvis']])
    m=(X[I['thigh_l']]+X[I['thigh_r']])/2; X=X+hip+up*.10-m
    for k,sd in enumerate('lr'):
        t,c,o=(I[q+sd] for q in('thigh_','calf_','foot_')); U,W=np.linalg.norm(X[c]-X[t]),np.linalg.norm(X[o]-X[c]); g=feet[k]+up*b['head'][o][2]-X[t]; w=np.linalg.norm(g); d=g/w; r=np.clip(w,abs(U-W)+.01,U+W-.005)
        out=X[t]-hip; out=out-up*(out@up); p=ah+.45*out/np.linalg.norm(out)+.15*up; p-=d*(p@d); p/=np.linalg.norm(p); a=(U*U+r*r-W*W)/(2*U*r); knee=X[t]+d*U*a+p*U*(max(0,1-a*a))**.5; end=X[t]+d*r
        T=least((X[c]-X[t])/U,(knee-X[t])/U); C=least(T@(X[o]-X[c])/W,(end-knee)/W); D_[t]=T@D_[t]; D_[c]=C@T@D_[c]
    return s.pose(D_,fk(b,D_,X[I['pelvis']]))
_r={}
GAP,LIPS=(0.,1.8,float(os.environ.get('GAPZ',-.42))),.42  # the T-rex's lips, in its head bone's axes: across, along the snout, up
def ride(k,clip,secs=2.,rows=None):
    d=json.load(open(MODELS+'/seat.json'))['horse_art'][0]; r=d['rider']; a=Model(MODELS+'/AkhalTekeCoat.glb',('Eye','Tongue')); s=solid(k); s.reset(); b=who(k); j=a.names.index(r['bone']); R0,X0=a.rest; V=lambda v:np.array([v[1],-v[0],v[2]],float)
    body=a.solid; high=0.; B=[];A=[];W=[];keep=[]
    for i in range(int(secs*FPS)):
        H=a.at(clip,i/FPS%a.seconds(clip)); R,X=Solid.back(H); M=R[j]@R0[j].T; to=lambda v:X[j]+M@(V(v)-X0[j]); sid=lambda q:np.array(r['footM'])*[1,q,1]
        sit=lambda q:seated(b,s,'RideQuad',i,to(r['seatM'])+M@[0,0,q],[to(sid(1)),to(sid(-1))],M@[0,-1,0],M@[0,0,1]); T=body.tubes(H); want=s.rise(sit(0.),T,M@[0,0,1]); high=want if i==0 else high+(want-high)*min(1,4/FPS); P=sit(high); B0=s.clip(sit(0.),T); c=s.clip(P,T); Q,o=s.step(P,T,1.,trunk=[0]*len(T)); e=s.clip(Q,T)
        c=B0; B.append(c[0]);A.append(e[0]);n=lambda q:(BONES[s.bone[q[1]]]+' in '+(BONES[s.bone[q[2]]] if q[2]<len(s.bone) else a.name(q[2]-len(s.bone)))) if q[1]>=0 else '';W.append((n(c),n(e)));keep.append((H,P,Q))
    return a,B,A,W,keep
def jaw(k,fly=WORK+'/../rex/fly.npz'):
    """Held, from the ragdoll of the thrown-body preview (7n9xzd/grab-film-tools/run.py), 30 a second while the jaws are shut."""
    Z=np.load(fly); F=Z['F']; ix={str(n):i for i,n in enumerate(Z['seg'])}; t0=float(Z['t0']); a=Model(MODELS+'/TRex.glb'); head=a.names.index('DEF-head'); s=solid(k); s.reset(); b=who(k); B=[];A=[];W=[];keep=[]
    mix=lambda p,q: (lambda u:u[0]@u[2])(np.linalg.svd(p+q))
    for i in range(int((110/30-t0)*FPS)):
        q=F[i*60//FPS]; g=lambda n:q[ix[n]]; D_=[]
        for j,n in enumerate(BONES): z=n.rpartition('_')[0]; D_.append(g(n) if n in ix else np.eye(3) if n=='Root' else mix(g('spine_01'),g('spine_03')) if n=='spine_02' else mix(g('spine_03'),g('head')) if n=='neck_01' else g('spine_03') if z=='clavicle' else D_[PAR[j]])
        D_=np.array(D_); P=s.pose(D_,fk(b,D_,q[-1].diagonal())); H=a.at('AttackGrab',t0+i/FPS); T=a.solid.tubes(H); mid=P[:,:3].mean(0); near=np.linalg.norm((T[:,:3]+T[:,3:6])/2-mid,axis=1)<1.8+T[:,6]; own=np.nonzero(near)[0]; T=T[near]
        h=H[head,3:].reshape(3,3); c=s.clip(P,T); Q,o=s.step(P,T,1.,trunk=[0]*len(T),jaws=np.concatenate([h[0],H[head,:3]+np.array(GAP)@h,h[2],[LIPS]])); e=s.clip(Q,T); n=lambda q:(BONES[s.bone[q[1]]]+' in '+(BONES[s.bone[q[2]]] if q[2]<len(s.bone) else a.name(own[q[2]-len(s.bone)]))) if q[1]>=0 else ''
        B.append((c[0],s.clip(P,T,limbs=True)[0]));A.append((e[0],s.clip(Q,T,limbs=True)[0]));W.append((n(c),n(e)));keep.append((H,P,Q))
    return a,B,A,W,keep
if __name__=='__main__':
    if sys.argv[1]=='jaw':
        for k in CAST:
            a,B,A,W,_=jaw(k); print(k,'before',np.round(np.array(B)*100).T[:,::8],'after',np.round(np.array(A)*100).T[:,::8]); print([w[1] for w in W[::8]])
    if sys.argv[1]=='ride':
        f=lambda x:'%5.1f'%(100*x); R=[]
        for k in CAST:
            for c in('Walk','Trot','Gallop'):
                a,B,A,W,_=ride(k,c); B,A=np.array(B),np.array(A); w=W[int(A.argmax())][1]; R.append(dict(clip='Ride'+c,body=k,after=A.max(),fa=float((A>.02).mean()),left=w)); print(f"{k:11}{c:8}{f(B.max())}{f(A.max())} | {f((B>.02).mean())}{f((A>.02).mean())} | {W[int(B.argmax())][0]} -> {w}")
        gate(R)
