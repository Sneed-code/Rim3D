"""Measures every first person hold, no pictures: python3 check.py [Gun_X ...]. Each line: a gun, then what is wrong with it (nothing: ok).
hip: where the muzzle and the holding hand are on the screen (0 0 left top, 1 1 right bottom). Wrong is: a hand that can't reach its place, a wrist
bent past its range, an elbow or a forearm in the picture's middle, a hand or an arm inside the gun, a gun too near the eye, sights off the middle,
a hand or a gun that moves faster than people do, a magazine nobody sees put in."""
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
def check(gun,body,solid=None):
    v=View(gun,body); bad=[]; h=v.settle(); at=lambda d,p:d.gunat+d.gunturn@np.array(p,float); say=lambda t:bad.append(t) if t not in bad else None
    m=screen(at(h,v.p['muzzle'])); g=screen(h.arm[1].wrist)
    def frame(d,tag,fov=85):
        for a,n in zip(d.arm,('left','right')):
            if a.short>.8: say(f'{tag}: the {n} hand is {a.short:.1f} cm short')
            if a.bent>38: say(f'{tag}: the {n} wrist is {a.bent:.0f} degrees past its range')
            if seg_seen(a.elbow,a.elbow+(a.wrist-a.elbow)*.8,(.36,.0,.64,.62),fov): say(f'{tag}: the {n} forearm crosses the middle')
        if solid is not None:
            for a,n in zip(d.arm,('left','right')):
                q=[d.gunturn.T@(a.elbow+(a.wrist-a.elbow)*t-d.gunat) for t in(.15,.4,.65,.85)]; w=min(solid.gap(x)-r for x,r in zip(q,(4.2,4.,3.3,2.6)))
                if w<-1.6: say(f'{tag}: the {n} forearm is {-w:.1f} cm inside the gun')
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
        w,b=check(g,body,s); n+=bool(b); print(g,w,*(b or ['ok']),sep='\n   ')
    print(n,'guns with something wrong')
