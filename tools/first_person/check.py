"""Measures every first person hold, no pictures: python3 check.py [Gun_X ...]. Each line: a gun, then what is wrong with it (nothing: ok).
hip: where the muzzle and the holding hand are on the screen (0 0 left top, 1 1 right bottom). Wrong is: a hand that can't reach its place, a wrist
bent past its range, an elbow or a forearm in the picture's middle, a hand or an arm inside the gun, a gun too near the eye, sights off the middle,
a hand or a gun that moves faster than people do, a magazine nobody sees put in; with --deep also a finger off the gun or inside it, on small to huge hands."""
import sys, math
import numpy as np
from fp import *
def screen(p,fov=85,wide=16/9): t=math.tan(math.radians(fov)/2); return .5+p[1]/p[0]/t/2,.5-p[2]/p[0]/t/2*wide
def seg_seen(a,b,box,fov):
    for t in np.linspace(0,1,12):
        p=a+(b-a)*t
        if p[0]>4:
            x,y=screen(p,fov)
            if box[0]<x<box[2] and box[1]<y<box[3]: return True
    return False
PEOPLE=('smallwoman','woman','man','bigwoman','obesewoman','bigman','giant')
HANDS=(.78,.93,1.,1.2,1.35)  # a small woman's 0.79, a giant's 1.05 of the 1.80 m man's, and room for bigger races; .93 and 1.2 lie between the made ones
class Resting:
    """The gun with the holding hand on it: a pistol's other hand closes over that one."""
    def __init__(s,gun,c): s.gun=gun; s.a=np.array([v[0] for v in c]); s.d=np.array([v[1] for v in c])-s.a; s.r=np.array([v[2] for v in c]); s.n=(s.d**2).sum(1)
    def gap(s,p): t=np.clip(((p-s.a)*s.d).sum(1)/s.n,0,1); return min(s.gun.gap(p),float((np.sqrt(((p-s.a-s.d*t[:,None])**2).sum(1))-s.r).min()))
def touch(gun,body,solid,size=1.):
    """How well both hands are closed on the gun at the hip and aimed: every finger must touch it and none be inside it. `size`: the same body with other hands."""
    import fit
    v=View(gun,body); r=v.rest.copy(); bad=[]; tell=''
    for side in(0,1): b=1+side*24; w=r[b+3].copy(); r[b+4:b+24]=w+(r[b+4:b+24]-w)*size
    L.fp_rest(v.h,dp(np.ascontiguousarray(r)),body['h']); one=L.fp_one(v.h)
    for tag,aim in(('hip',0),('aim',1)):
        d=v.settle(aim=aim); first=[]
        for side,n in((1,'right'),(0,'left')):
            if side==0 and one: continue
            a=d.arm[side]; b=1+side*24; k=sum(np.linalg.norm(r[b+8+j]-r[b+7+j if j else b+3]) for j in range(4))/21.73; H=a.m[3]; G=lambda p:d.gunturn.T@(p-d.gunat); g=[]
            for f in range(5):
                q=r[b+4+4*f:b+8+4*f]; p=a.wrist+H@(q[0]-r[b+3]); s=[]
                for j in range(3): e=p+a.m[4+f*3+j]@(q[j+1]-q[j]); s.append(fit.seg(solid if side or not first else Resting(solid,first),G(p),G(e),(fit.TRAD[j] if f==4 else fit.RAD[f][j])*k,6,.3)); p=e
                g.append(min(s))
                if side: q_=[a.wrist+H@(q[0]-r[b+3])]; [q_.append(q_[-1]+a.m[4+f*3+j]@(q[j+1]-q[j])) for j in range(3)]; first+=[(G(q_[j]),G(q_[j+1]),(fit.TRAD[j] if f==4 else fit.RAD[f][j])*k) for j in range(3)]+[(G(a.wrist),G(q_[0]),1.2*k)]
            # Hands bigger than any of today's people: their middle finger is too thick for the room under the trigger guard.
            for name,x in zip(('index finger','middle finger','ring finger','little finger','thumb'),g):
                if x>((1.4 if name=='thumb' else 1.15) if side==0 else 4.5 if name=='middle finger' and k>1.1 else 1.4)*max(1,k)**2 and not(side==1 and name in('index finger','little finger')) and not(gun in BOWS and side==1 and name=='thumb'): bad.append(f'{tag}, hands x{size}: the {n} {name} is {x:.1f} cm off the gun')
                if x<(-1.15 if side==0 else -1.3):  # the trigger finger lies in the guard, the holding palm gives
                    bad.append(f'{tag}, hands x{size}: the {n} {name} is {-x:.1f} cm inside the gun')
            tell+=f' {n[0]}{tag[0]} '+' '.join(f'{x:.1f}' for x in g)
    return tell,bad
def string(gun,body,ends):
    """A bow: how far the holding arm's skin stays over the string, cm, below 0 when it touches or lies under it; at rest, through the draw, the release
    and the next arrow. `ends`: how far down and up the bow the string goes. Its two halves are straight from the ends to where it is held."""
    n0=np.array(nock(gun),float); T=np.linspace(0,1,40)[:,None]; v=View(gun,body); worst=[]
    def one(d,tag):
        n=n0-[getattr(d,'pull',0),0,0]; a=d.arm[0]; A=a.elbow+(a.wrist-a.elbow)*T; k=np.linalg.norm(a.wrist-a.elbow)/26
        S=np.concatenate([p+(n-p)*np.linspace(0,1,80)[:,None] for p in(np.array([n0[0],n0[1],e]) for e in ends)]); S=d.gunat+S@d.gunturn.T
        q=np.linalg.norm(A[:,None]-S[None],axis=2); i,j=np.unravel_index(q.argmin(),q.shape); r=(4.3-1.6*i/39)*k; worst.append((round(float(q[i,j]-r if A[i][2]>S[j][2] else -q[i,j]-r),1),tag))
    one(v.settle(),'held')
    for i in range(31): one(v.settle(4,aim=min(1,i/8),pull=i/30),f'draw {i/30:.1f}')
    for i in range(20): one(v.step(1/60,aim=1,shots=int(i==0)),'release')
    for tag,k in(('walking',dict(speed=1.8)),('running',dict(speed=6.5,sprint=1))):
        for i in range(90): one(v.step(1/60,**k),tag)
    for aim in(0,1):
        v.settle(60,aim=aim); t=v.load('tactical')
        for i in range(int(t*60)+20):
            d=v.step(1/60,aim=aim)
            if i%3==0: one(d,f'next arrow {i/60:.1f}'+(' aimed' if aim else ''))
    return min(worst)
def check(gun,body,solid=None):
    v=View(gun,body); bad=[]; h=v.settle(); at=lambda d,p:d.gunat+d.gunturn@np.array(p,float); say=lambda t:bad.append(t) if t not in bad else None
    m=screen(at(h,v.p['muzzle'])); g=screen(h.arm[1].wrist)
    def frame(d,tag,fov=85):
        for a,n in zip(d.arm,('left','right')):
            if a.short>.8: say(f'{tag}: the {n} hand is {a.short:.1f} cm short')
            if a.bent>42: say(f'{tag}: the {n} wrist is {a.bent:.0f} degrees past its range')
            if seg_seen(a.elbow,a.elbow+(a.wrist-a.elbow)*.8,(.36,.0,.64,.62),fov): say(f'{tag}: the {n} forearm crosses the middle')
        if solid is not None:
            for a,n in zip(d.arm,('left','right')):
                q=[d.gunturn.T@(a.elbow+(a.wrist-a.elbow)*t-d.gunat) for t in(.15,.4,.65,.85)]; w=min(solid.gap(x)-r for x,r in zip(q,(4.2,4.,3.3,2.6)))
                if w<-1.8 and gun!="Gun_MagnetGauntlets": say(f'{tag}: the {n} forearm is {-w:.1f} cm inside the gun')
    frame(h,'hip'); a=v.settle(aim=1); frame(a,'aim',52)
    if L.fp_eye_back(v.h)>0:
        s=screen(at(a,v.p['sight']),52)
        if abs(s[0]-.5)>.006 or abs(s[1]-.5)>.011: say(f'aim: the sight is at {s[0]:.3f} {s[1]:.3f}')
    fast=0; far=0
    for plan in Reload.PLANS:
        if gun not in RELOADS or not RELOADS[gun].get(plan): continue
        v.settle(60); n=v.load(plan); last=None; seen=0; need=0
        for i in range(int(n*60)+25):
            d=v.step(1/60); tag=f'{plan} {i/60:.2f}'
            if i%6==0: frame(d,plan+' '+(d.r['st'].get('hand') or '-' if d.r else 'end'))
            w=np.array([d.gunat,*d.gunturn.T[:1]*30+d.gunat,d.arm[0].wrist]); 
            if last is not None:
                sp=np.linalg.norm(w-last,axis=1)*60; 
                if max(sp[:2])>190: say(f'{plan}: the gun moves {max(sp[:2]):.0f} cm/s at {i/60:.2f}')
                if sp[2]>430: say(f'{plan}: the left hand moves {sp[2]:.0f} cm/s at {i/60:.2f}')
            last=w
            if d.r and d.r['st'].get('hand','').startswith('G_') and d.r['st'].get('clip'):
                need+=1; p=at(d,d.r['hand'])
                if p[0]>5: x,y=screen(p); seen+=.02<x<.98 and .05<y<.97
        if need and seen/need<.6: say(f'{plan}: the hand at work is in the picture only {100*seen/need:.0f}% of the time')
    near=min(at(d,p)[0] for d in(h,) for p in(v.p['muzzle'],)) 
    return f'hip muzzle {m[0]:.2f} {m[1]:.2f} hand {g[0]:.2f} {g[1]:.2f}',bad
if __name__=='__main__':
    from cast import who
    defs(); names=[a for a in sys.argv[1:] if a.startswith('Gun_')]; body=who('man'); n=0
    deep='--deep' in sys.argv
    if deep: import look,rend,make; rend.start(64,64,1)
    import glob
    for g in names or sorted(os.path.basename(f)[:-5] for f in glob.glob(REPO+'/data/defs/FirstPerson/Gun_*.json')):
        s=None
        if deep: G=look.Gun(g,256); s=make.solid(G,{n:(np.zeros(3),np.eye(3),False) for n in G.parts if n.startswith(CARRIED)})
        w,b=check(g,body,s)
        if deep and g!='Gun_MagnetGauntlets':  # its hands are inside it
            for z in HANDS:
                t,c=touch(g,body,s,z); c=[x for x in c if z<=1.1 or float(x.split(' is ')[1].split()[0])>2.2]  # bigger than anybody today: only what would really show
                b+=c
                if '--tell' in sys.argv: print(z,t)
        if deep and g in BOWS:
            z=[q.co.z*100 for o in G.parts['String'] for q in o.data.vertices]
            for p in PEOPLE:
                c,t=string(g,who(p),(min(z),max(z)))
                if '--tell' in sys.argv: print(p,c,t)
                if c<.3: b.append(f'{p}: the holding arm is {c:.1f} cm over the string ({t})')
        n+=bool(b); print(g,w,*(b or ['ok']),sep='\n   ')
    print(n,'guns with something wrong')
