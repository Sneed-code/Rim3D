"""Closes the hands on a gun: palm down on it, then every finger joint until its flesh touches the gun (FirstPerson defs, `shapes`).
python3 fit.py Gun_AssaultRifle [spot ...]   spots: main off G_MagGrab ...; writes the shapes and places into the gun's own def.
A spot's `at`, `fingers`, `palm` are what a person (or Astra) chose: where the palm goes, where the fingers point, where the palm looks.
`lay` false: the palm stays exactly there. `reach`: a point of the gun the index finger goes to (the trigger) instead of closing.
`press`: the same for a thumb. `close`: 0 to 1, how far the fingers may close where they find nothing (0.45)."""
import json, math, os, sys
import numpy as np
from fp import *
def arot(a,t):
    a=a/np.linalg.norm(a); return rot(a,math.radians(t))
def fr(a,b):
    x=a/np.linalg.norm(a); y=b-x*(b@x); y/=np.linalg.norm(y); return np.stack([x,y,np.cross(x,y)],1)
class Hand:
    """fpRestHand and fpFingers of FirstPersonView.cpp."""
    def __init__(s,r,side,size=1.):  # r: rest() rows, side 0 left 1 right; size: the same hand so many times as big
        r=r*size; b=1+side*24; s.w=r[b+3]; s.broad=np.linalg.norm(r[b+4]-r[b+16])+1.9*size; s.f=[r[b+4+4*i:b+8+4*i] for i in range(4)]; s.t=r[b+20:b+24]; al=s.f[1][0]-s.w; ac=s.f[0][0]-s.f[3][0]; s.across=ac/np.linalg.norm(ac)
        p=np.cross(al/np.linalg.norm(al),s.across); p=p/np.linalg.norm(p)*(1 if side else -1)
        if p@np.array([0,-1. if side else 1.,-1])<0: p=-p
        s.F=fr(al,p); n=np.linalg.norm(al); s.palm=s.w+s.F[:,0]*n*.72+s.F[:,1]*n*.17
    def place(s,at,fingers,palm): return fr(np.array(fingers,float),np.array(palm,float))@s.F.T,np.array(at,float)
    def finger(s,i,bend,aside,M,at):
        """Joints and turns of one finger with the hand turned M, palm at `at`."""
        q=s.f[i]; R=M; p=at+M@(q[0]-s.palm); out=[p]; tu=[]
        for j in range(3):
            a=q[j+1]-q[j]; own=arot(np.cross(a,s.F[:,1]),bend[j])
            if j==0: own=arot(np.cross(a,s.across),aside)@own
            R=R@own; p=p+R@a; out.append(p); tu.append(R)
        return np.array(out),tu
    def thumb(s,v,M,at):
        q=s.t; R=M; p=at+M@(q[0]-s.palm); out=[p]; tu=[]
        for j in range(3):
            a=q[j+1]-q[j]; R=R@arot(np.cross(a,s.F[:,1]),v[j][1])@arot(np.cross(a,-s.across),v[j][0]); p=p+R@a; out.append(p); tu.append(R)
        return np.array(out),tu
class Solid:
    def __init__(s,V,F):
        from mathutils.bvhtree import BVHTree
        s.t=BVHTree.FromPolygons(V.tolist(),F.tolist())
    def gap(s,p):
        """Distance to the gun, below zero inside it."""
        h=s.t.find_nearest(p.tolist())
        if h[0] is None: return 99.
        d=p-np.array(h[0]); n=np.array(h[1])
        if d@n>=0 or h[3]<1e-4: return h[3]
        if h[3]>.6:  # past a sharp edge the nearest face can look away though the point is outside: what do rays hit, backs or fronts?
            back=0
            for q in s.WAYS:
                r=s.t.ray_cast(p.tolist(),q)
                if r[0] is not None: back+=1 if np.array(r[1])@q>0 else -1
                else: back-=2
            if back<=0: return h[3]
        return -h[3]
    WAYS=[(.31,.95,.07),(-.31,-.95,.07),(.95,-.2,.24),(-.95,.2,.24),(.1,-.15,.98),(-.1,.15,-.98),(.6,.6,-.53)]
def ray(solid,a,d):
    h=solid.t.ray_cast(list(map(float,a)),list(map(float,d))); return None if h[0] is None else np.array(h[0])
def zone(solid,at):
    """The fore-end an off hand can close on, found from the gun's own shape round the point `at`: from where the magazine, its housing or the
    trigger guard hangs down (behind) to where the wood or metal ends (ahead). (back, front, underside z, half width)."""
    def under(x):
        z=[p[2] for y in(-.8,0,.8) for p in[ray(solid,(x,at[1]+y,at[2]-40),(0,0,1))] if p is not None and p[2]<at[2]+7]; return min(z) if z else None
    base=[u for u in(under(at[0]+d) for d in np.arange(-3,3.1,.5)) if u is not None]
    if not base: return None
    base=float(np.median(base)); back=front=at[0]
    while back>at[0]-30:
        u=under(back-.25)
        if u is None or u<base-1.5: break
        back-=.25
    while front<at[0]+30:
        u=under(front+.25)
        if u is None or u>base+2.2 or u<base-1.5: break
        front+=.25
    w=[abs(p[1]) for x in np.arange(back+1,min(front,back+10),1.) for s in(-1,1) for p in[ray(solid,(x,s*20,base+1.8),(0,-s,0))] if p is not None]
    return back,front,base,float(np.median(w)) if w else 2.2
def smooth(solid,z):
    """The fore-end without its slots, screws and levers: at every place along it the outline round its cross-section, as flesh lies over it."""
    back,front,under,half=z; mid=np.array([0,0,under+max(1.6,half)]); A=np.radians(np.arange(0,360,12)); X=np.arange(back-1,front+1.01,.5); R=np.zeros((len(X),len(A)))
    for i,x in enumerate(X):
        pts=[]
        for a in A:
            d=np.array([0,math.cos(a),math.sin(a)]); h=ray(solid,mid+[x,0,0]+d*25,-d); r=0 if h is None else max(0,(h-mid-[x,0,0])@d); pts.append(d[1:]*min(r,7.))
        pts=np.array(pts); D=np.stack([np.cos(A),np.sin(A)],1); sup=(pts@D.T).max(0)  # the hull, as how far it reaches each way
        R[i]=[min(sup[j]/(D[j]@D[k]) for j in range(len(A)) if D[j]@D[k]>.2) for k in range(len(A))]
    w=4; R=np.array([np.median(R[max(0,i-w):i+w+1],0) for i in range(len(X))])
    V=[mid+[x,0,0]+r*np.array([0,math.cos(a),math.sin(a)]) for x,rr in zip(X,R) for r,a in zip(rr,A)]; n=len(A); F=[]
    for i in range(len(X)-1):
        for j in range(n): p,q=i*n+j,i*n+(j+1)%n; F+=[[p,p+n,q],[q,p+n,q+n]]
    c=len(V); V+=[mid+[X[0],0,0],mid+[X[-1],0,0]]; e=(len(X)-1)*n; F+=[[c,j,(j+1)%n] for j in range(n)]+[[c+1,e+(j+1)%n,e+j] for j in range(n)]
    V,F=np.array(V),np.array(F); t=V[F]
    if np.einsum('ij,ij->i',t[:,0]-mid,np.cross(t[:,1]-mid,t[:,2]-mid)).sum()<0: F=F[:,::-1]
    return Solid(V,F)
SIDE=(-23,-7,6,17)  # the resting hand's fingers stand apart like a fan (21, 6, -5, -13 degrees); round a gun they close up side by side
PALM=((-2.6,2.4,.5,1.2),(-3.4,-1.6,.6,.8),(0,2.8,.3,1.),(0,-2.6,.3,.5),(2.2,0,.2,.4))  # along the hand, towards the thumb, how thick the flesh, how much it is seen: ball of the thumb, heel, knuckles
def snug(solid,h,M,at,k,far=3.):
    """How far the palm stays off the gun, all over it, and most of all the web between thumb and palm, which the player looks at from above:
    the gun lies deep in the hand, no light between them."""
    c=sum(w*min(far,abs(solid.gap(at+M@(h.F[:,0]*a+h.across*b)*k)-r*k)) for a,b,r,w in PALM)
    for p,r in((h.t[1],1.05),(h.t[0]*.5+h.f[0][0]*.5,.9),(h.t[1]*.5+h.f[0][0]*.5,.7)): c+=2.2*min(far+1,abs(solid.gap(at+M@(p-h.palm))-r*k))
    return c
def loose(g):
    """What a finger costs that touches nowhere, or lies in the gun."""
    m=min(g); return 4*max(0,m-.45)+5*max(0,-m-.4)
def clear(solid,p,w):
    """What a forearm costs that lies in the gun, at the hip and aimed: `w` from make.py's wrist()."""
    c=0
    for v in w:
        for t,r in((.15,4.2),(.4,4.),(.65,3.3),(.85,2.6)): c+=2.5*max(0,r-.9-solid.gap(v[3]+(v[4]-v[3])*t))
    return c
def strain(w,aimed=.45,free=22):
    """What a wrist's bend costs, hip then aimed: a natural hand goes on where the forearm points. Aside it hardly bends, back it may a little."""
    c=0
    for (past,flex,dev,*_),share in zip(w,(1.,aimed)): c+=share*(.004*max(0,past-8)**2+.05*max(0,past-20)**2+.012*max(0,abs(dev)-6)**2+.006*max(0,abs(flex)-free)**2)
    return c
def grip(solid,h,spot,base,k,bent):
    """Where and how a hand closes on a fore-end: its heel just ahead of the magazine (as far back as the hand's own breadth lets it), the palm
    under and against the near side without a gap, in line with the forearm, the fingers round the far side, the thumb along the near one. Of the
    ways to turn the hand it takes the one with most flesh on the gun that the arm does without bending its wrist. `bent(at,fingers,palm,swing)`:
    see make.py's wrist(). Returns the spot and the smoothed fore-end the fingers close on."""
    p=np.array(spot['point'],float); z=zone(solid,p)
    if z and isinstance(spot['foreEnd'],list): z=(*[float(v) for v in spot['foreEnd']],*z[2:])  # a pump: only the part that slides
    if not z: raise SystemExit('no fore-end found; pose this hand by hand')
    back,front,under,half=z; back=max(back,min(13.,front-h.broad)); soft=smooth(solid,z); both=Both(soft,solid); best=None; base['aside']=list(SIDE); tries=[]
    x=min(back+spot.get('ahead',.4)+h.broad*.5,max(front-h.broad*.35,back+h.broad*.3)); mid=np.array([x,0,under+min(half,2.2)])
    for roll in(-12,0,12,24,36):
        for yaw in(14,24,34,44,54,64):
            a,b=math.radians(roll),math.radians(yaw); palm=np.array([0,math.sin(a),math.cos(a)]); f=np.array([0,math.cos(a),-math.sin(a)]); f=f*math.cos(b)+np.array([math.sin(b),0,0]); M,at0=h.place(p,f,palm)
            for sh,on in((sh,on) for sh in(-1.,.6,1.8,3.) for on in(0,2.5,5.)):
                if on and x+on>front-h.broad*.3: continue
                want=mid+f*sh*k-palm*3.2-p; want[0]=mid[0]+on-p[0]+min(1.5,sh)*f[0]*k*.5; at=lay(h,soft,at0+want,M,k,most=12.); c=.35*on
                for i in range(4):
                    B=close(h,both,i,M,at,k,1,base['aside'][i]); P,T=h.finger(i,B,base['aside'][i],M,at)
                    g=[seg(both,P[j],P[j+1],RAD[i][j]*k,4,.3) for j in range(3)]; c+=.7*sum(min(3.,abs(v)) for v in g)*(1,1,1,1.3)[i]+loose(g)+(5 if B[0]>80 else 0)
                    pad=P[2]*.4+P[3]*.6; c+=.5*max(0,half*.6-pad[1])+.25*max(0,under+.8-pad[2])
                c+=.9*snug(soft,h,M,at,k); tries.append((c,roll,yaw,sh,f,palm,want,at))
    tries.sort(key=lambda t:t[0])
    for c,roll,yaw,sh,f,palm,want,at in tries:
        if best and c>best[0]: break  # no arm makes up for that
        for sw in(-16,-4,8,20,32,44):
            w=bent(at-p,f,palm,sw); e=c+strain(w)+clear(solid,p,w)+.004*abs(sw)
            if best is None or e<best[0]: best=(e,dict(spot,fingers=[round(float(v),3) for v in f],palm=[round(float(v),3) for v in palm],want=list(want),swing=sw),roll,yaw,sh,w,c)
    q=best[1]; q.update(lay=True,close=1,thumbAlong=under); q['say']=f'fore-end {back:.0f} to {front:.0f}, turned {best[2]} {best[3]} {best[4]:.0f} elbow {q["swing"]}, wrist '+' '.join('%.0f/%.0f/%.0f'%w[:3] for w in best[5])+f', flesh {best[6]:.1f} of {best[0]:.1f}'; return q,both
def bar(solid,h,spot,base,k,bent):
    """The same for a handle: a fist round a bar through the spot's own point, along `bar` (the index finger's side), from whatever side holds best.
    `sides`: from which side the palm may come, degrees round it (0 from the left of an upright grip or from below a level one, 90 from behind the
    upright, from the left of the level one, 180 from above it)."""
    p=np.array(spot['point'],float); a=np.array(spot['bar'],float); a/=np.linalg.norm(a); up=abs(a[2])>.7; e1=np.array([0,1.,0]) if up else np.array([0,0,1.]); e2=np.array([1.,0,0]) if up else np.array([0,1.,0])
    e1=e1-a*(e1@a); e1/=np.linalg.norm(e1); e2=e2-a*(e2@a)-e1*(e2@e1); e2/=np.linalg.norm(e2); lo,hi=spot.get('sides',[0,90]); base['aside']=[-4,-1,1,3]; best=None
    for side in np.arange(lo,hi+1,15):
        n=e1*math.cos(math.radians(side))+e2*math.sin(math.radians(side)); f=np.cross(a,n)
        M,_=h.place(p,f,n)
        if (M@h.across)@a<0: f=-f; M,_=h.place(p,f,n)
        for yaw in(-52,-40,-26,-12,0,12):
            g=arot(n,yaw)@f; M,at0=h.place(p,g,n)
            for sh in(-1.6,-.6,.4,1.4):
                want=g*sh*k-n*4.5*k+a*spot.get('along',0); at=lay(h,solid,at0+want,M,k,most=9.); c=0
                for i in range(4):
                    B=close(h,solid,i,M,at,k,1,base['aside'][i],True); P,T=h.finger(i,B,base['aside'][i],M,at); q=[seg(solid,P[j],P[j+1],RAD[i][j]*k,4,.3) for j in range(3)]
                    pad=P[2]*.4+P[3]*.6; c+=sum(min(2.5,abs(v)) for v in q)+30*max(0,min(q)-.45)+1.5*max(0,-min(q)-.4)+.6*max(0,.8-(pad-p)@n)
                c+=2.5*min(4.,abs(solid.gap(at)-.15*k))+sum(1.3*min(4.,abs(solid.gap(at+M@(v-h.palm))-r*k)) for v,r in((h.t[1],1.05),(h.t[1]*.5+h.f[0][0]*.5,.7)))
                for sw in(4,16,28,40):
                    w=bent(at-p,g,n,sw); e=c+strain(w)+clear(solid,p,w)+.01*sw
                    if best is None or e<best[0]: best=(e,dict(spot,fingers=[round(float(v),3) for v in g],palm=[round(float(v),3) for v in n],want=[float(v) for v in want],swing=sw),side,yaw,sh,w,c)
    q=best[1]; q.update(lay=True,close=1); q['say']=f'bar held from {best[2]} {best[3]} {best[4]:.1f}, wrist '+' '.join('%.0f/%.0f/%.0f'%w[:3] for w in best[5])+f', flesh {best[6]:.1f} of {best[0]:.1f}'; return q,solid
def high(solid,h,spot,base,k,fore):
    """The shooting hand on a pistol: as high up the grip as the gun lets it, the back of the grip deep between thumb and index finger, the palm
    against it without a gap, the other fingers up under the guard, the index finger able to lie on the trigger. `fore`: where the forearm points, held
    and aimed."""
    p=np.array(spot['point'],float); goal=np.array(spot['reach'],float); gx,gz=spot['guard']; long_=sum(np.linalg.norm(h.f[0][j+1]-h.f[0][j]) for j in range(3)); best=None
    for side in(26,33,40):  # the palm looks at the gun's side and this far ahead: it lies on the back corner of the grip
        a=math.radians(side)
        for down in(-12,0,12,24):
            n=np.array([math.sin(a),-math.cos(a),0]); f=np.array([math.cos(math.radians(down)),0,-math.sin(math.radians(down))]); f=f-n*(f@n); f/=np.linalg.norm(f); M,at0=h.place(p,f,n); s=M@h.across
            w=[(0,float(np.degrees(np.arctan2(l@n,l@f))),float(np.degrees(np.arctan2(l@np.cross(f,n),l@f)))) for l in fore]; bend=strain(w,.05,32)
            for up in np.arange(-1.5,6.1,.75):
                for on in(-3.,-2.,-1.,0,1.,2.):
                    want=f*on*k+s*up-n*7*k; at=lay(h,solid,at0+want,M,k,most=9.*k); c=bend+.9*(6-up)
                    root=at+M@(h.f[0][0]-h.palm); d=np.linalg.norm(goal-root); c+=1.5*max(0,d-long_*.93)**2+.5*max(0,long_*.62-d)**2+2*max(0,root[2]-goal[2]-2.*k)**2
                    for q,r in((h.t[1]*.5+h.f[0][0]*.5,.8),(h.t[0]*.4+h.f[0][0]*.6,.9)):
                        g=solid.gap(at+M@(q-h.palm))-r*k; c+=2.5*min(3.,abs(g))+(6*g*g if g<-.3 else 0)
                    web=at+M@(h.t[1]*.5+h.f[0][0]*.5-h.palm); c+=1.6*max(0,abs(web[1])-1.1*k)+1.3*max(0,abs(at[1])-1.6*k)  # the back of the grip in the middle of the web and the palm, not beside the hand
                    c+=.5*sum(min(3.,abs(solid.gap(at+M@(h.F[:,0]*a_+h.across*b_)*k)-r*k)) for a_,b_,r in((-2.6,2.4,.5),(-3.4,-1.6,.6),(-2.6,0,.4),(0,0,.2)))
                    if best and c>best[0]: continue
                    for i in(1,2,3):
                        B=close(h,solid,i,M,at,k,1,base['aside'][i]); P,_=h.finger(i,B,base['aside'][i],M,at); c+=.6*sum(min(3.,abs(seg(solid,P[j],P[j+1],RAD[i][j]*k,4,.3))) for j in range(3))
                        if i==1: c+=.8*max(0,gz-P[2][2]-1.6)+sum(4*max(0,q[2]+RAD[1][1]*k-goal[2]+1.1)**2+6*max(0,-seg(solid,P[j],q,RAD[1][j]*k,4,.3)-.15) for j,q in enumerate(P[1:]))  # under the guard where the finger really passes
                    if best is None or c<best[0]: best=(c,dict(spot,fingers=[round(float(v),3) for v in f],palm=[round(float(v),3) for v in n],want=list(want)),side,down,up,on,w,web,M,at)
    q=best[1]; ahead(solid,h,q,best[8],best[9],.2); q.update(lay=True,close=1,slide=False); q['say']=f'first hand turned {best[2]} {best[3]} up {best[4]:.1f} {best[5]:.1f} web {best[7][1]:.1f}, wrist '+' '.join('%.0f/%.0f'%v[1:] for v in best[6])+f', {best[0]:.1f}'; return q
def ahead(gun,h,q,M,at,up):
    """A thumb's place along the pistol's left side, pointing ahead."""
    root=at+M@(h.t[0]-h.palm); web=at+M@(h.t[1]*.5+h.f[0][0]*.5-h.palm); long_=sum(np.linalg.norm(h.t[j+1]-h.t[j]) for j in range(3))
    for z in(0,-.6,.6,-1.2):
        g=ray(gun,(root[0]+.86*long_,-20,web[2]+up+z),(0,1,0))
        if g is not None and g[1]<0: q['press']=[float(v) for v in g]; return
UNDER=2.4  # how far the second hand's web lies below the first one's
UP=.4  # its thumb's tip over its web
TH=3.  # what a hole beside its thumb's root costs
def along(solid,h,q,M,at,up):
    """The second hand's thumb: pointing ahead, against whatever is there, the gun or the first hand's thumb."""
    root=at+M@(h.t[0]-h.palm); web=at+M@(h.t[1]*.5+h.f[0][0]*.5-h.palm); long_=sum(np.linalg.norm(h.t[j+1]-h.t[j]) for j in range(3)); p=np.array([root[0]+.86*long_,root[1]-6,max(web[2]+up,solid.web[2]-1.8)])
    while p[1]<0 and solid.gap(p)>.1: p[1]+=.1
    q['press']=[float(v) for v in p]
class Flesh:
    """The gun with a hand already on it: the other hand closes on both."""
    def __init__(s,gun,h,shape,M,at,k):
        s.gun,s.t=gun,gun.t; c=[]; at=np.array(at,float); go=lambda p:at+M@(p-h.palm); x=h.F[:,0]
        for i in range(4):
            P,_=h.finger(i,shape['bend'][3*i:3*i+3],shape['aside'][i],M,at); c+=[(P[j],P[j+1],RAD[i][j]*k) for j in range(3)]; c.append((go(h.w+h.across*(1.3-.85*i)*k+x*1.2*k),go(h.f[i][0]),1.2*k))
        P,_=h.thumb(np.array(shape['thumb'],float).reshape(3,2),M,at); c+=[(P[j],P[j+1],TRAD[j]*k) for j in range(3)]; c.append((go(h.w-x*7*k),go(h.w),2.2*k)); s.web=go(h.t[1]*.5+h.f[0][0]*.5)
        s.a=np.array([v[0] for v in c]); s.d=np.array([v[1] for v in c])-s.a; s.r=np.array([v[2] for v in c]); s.n=(s.d**2).sum(1)
    def hand(s,p):
        t=np.clip(((p-s.a)*s.d).sum(1)/s.n,0,1); return float((np.sqrt(((p-s.a-s.d*t[:,None])**2).sum(1))-s.r).min())
    def gap(s,p): return min(s.gun.gap(p),s.hand(p))
def pair(solid,h,spot,base,k,bent):
    """The other hand on a pistol: its palm fills the side of the grip that the first hand leaves free, its fingers lie over that hand's fingers,
    the index finger up under the trigger guard, the thumb ahead along the frame. `solid` is a Flesh; `guard` the guard's underside."""
    p=np.array(spot['point'],float); base['aside']=list(SIDE); tries=[]; gx,gz=spot['guard']; best=None
    for side in(-8,0,8):  # which way the palm looks: 0 straight at the gun's side, below it half back at the shooter
        a=math.radians(side)
        for down in(0,12,24,36):  # the fingers point ahead and this far down
            for tip in(0,14):
                n=np.array([math.sin(a),math.cos(a)*math.cos(math.radians(tip)),math.sin(math.radians(tip))]); f=np.array([math.cos(math.radians(down)),0,-math.sin(math.radians(down))]); f=f-n*(f@n); f/=np.linalg.norm(f); M,at0=h.place(p,f,n)
                for on in spot.get('on',(-6,-4.5,-3,-1.5,0)):
                    # as high as the guard lets the index finger's root
                    root=M@(h.f[0][0]-h.palm); z=gz-RAD[0][0]*k-.1-root[2]
                    for low in(0,.9,1.8,2.7,3.6):
                        want=np.array([p[0]+on,p[1],0])-n*8*k; want[2]=z-low+n[2]*-0.; want=want-p; at=lay(h,solid,at0+want,M,k,most=11.*k); c=.25*low+.9*max(0,on+3); J=[]
                        for i in range(4):
                            B=close(h,solid,i,M,at,k,1,base['aside'][i]); P,T=h.finger(i,B,base['aside'][i],M,at); J.append(P); g=[seg(solid,P[j],P[j+1],RAD[i][j]*k,4,.3) for j in range(3)]
                            c+=.8*sum(min(3.,abs(v)) for v in g)+(5 if B[0]>80 else 0)
                        for q in(J[0][1],J[0][2],J[0][3]): c+=2.*max(0,q[2]+RAD[0][1]*k-gz-.1)+.4*max(0,gz-q[2]-2.6)
                        web=at+M@(h.t[1]*.5+h.f[0][0]*.5-h.palm); c+=8*max(0,web[2]+UNDER*k-solid.web[2])  # under the first hand's thumb, not over it: the same grip on every handgun
                        c+=(0 if spot.get('beside') else TH)*sum(min(3.,max(0,solid.gap(at+M@(h.t[0]*(1-t)+h.t[1]*t-h.palm))-1.15*k)) for t in(.3,.65,1.))  # no hole beside the thumb's root
                        c+=snug(solid,h,M,at,k,6.); tries.append((c,side,down,on,f,n,want,at))
    tries.sort(key=lambda t:t[0])
    for c,side,down,on,f,n,want,at in tries:
        if best and c>best[0]: break
        for sw in(-16,-4,8,20,32):
            w=bent(at-p,f,n,sw); e=c+strain(w)+.004*abs(sw)
            if best is None or e<best[0]: best=(e,dict(spot,fingers=[round(float(v),3) for v in f],palm=[round(float(v),3) for v in n],want=list(want),swing=sw),side,down,on,w,c,h.place(p,f,n)[0],at)
    q=best[1]; q.update(lay=True,close=1); (ahead(solid.gun,h,q,best[7],best[8],-.6) if spot.get('beside') else along(solid,h,q,best[7],best[8],UP)); q['say']=f'second hand turned {best[2]} {best[3]} {best[4]:.1f}, wrist '+' '.join('%.0f/%.0f/%.0f'%w[:3] for w in best[5])+f', flesh {best[6]:.1f} of {best[0]:.1f}'; return q,solid
class Both:
    """The smoothed fore-end over the real one: no finger falls into a slot, none goes into a fin that stands out."""
    def __init__(s,soft,real): s.a,s.b,s.t=soft,real,soft.t
    def gap(s,p): return min(s.a.gap(p),s.b.gap(p))
RAD=((.86,.76,.68),(.9,.8,.7),(.86,.76,.66),(.76,.68,.6)); TRAD=(1.15,.95,.8)
def seg(solid,a,b,r,n=5,first=.25): return min(solid.gap(a+(b-a)*t)-r for t in np.linspace(first,1,n))
def lay(h,solid,at,M,k,far=3.,most=7.):
    """The palm comes down on the gun along its own normal."""
    n=M@h.F[:,1]; u=M@h.F[:,0]; s=M@h.across; pts=[(np.zeros(3),.15*k)]+[(u*a*k+s*b*k-n*.0,.25*k) for a in(-2.2,0,2.2) for b in(-2.4,0,2.4)]
    p=at-n*far; moved=0
    while moved<most:
        g=min(solid.gap(p+q)-r for q,r in pts)
        if g<=0: return p-n*.08
        g=max(.1,g*.95); p=p+n*g; moved+=g
    return at
def close(h,solid,i,M,at,k,limit,aside,back=False):
    b=[2.,4.,2.]; step=(2.,2.4,1.5); lim=[88*limit,100*limit,62*limit]; free=[0,1,2]
    # Where a straight finger would lie in the gun (a handle close to its side) it goes round already bent.
    inside=lambda q:min(seg(solid,P[j],P[j+1],RAD[i][j]*k) for P in[h.finger(i,q,aside,M,at)[0]] for j in(1,2))
    if limit>=1 and inside(b)<-.25:
        for q in(([-8.,2.,1.],[-16.,2.,1.],[-24.,2.,1.]) if back else ())+([17.,19.,11.],[32.,34.,20.],[47.,49.,29.],[62.,64.,38.]):  # laid back along its side, or bent
            if inside(q)>-.1: b=q; break
    while free:
        g=list(b)
        for j in free: g[j]=min(lim[j],b[j]+step[j])
        if g==b: break
        P,_=h.finger(i,g,aside,M,at); hit=[j for j in range(free[0],3) if seg(solid,P[j],P[j+1],RAD[i][j]*k)<0]
        if hit: free=[j for j in free if j>max(hit)]
        else: b=g
    return b
def descend(cost,x,step,lo,hi,rounds=60):
    x=np.array(x,float); c=cost(x); step=np.array(step,float)
    for _ in range(rounds):
        any_=False
        for i in range(len(x)):
            for sg in(1,-1):
                y=x.copy(); y[i]=min(hi[i],max(lo[i],y[i]+sg*step[i])); d=cost(y)
                if d<c-1e-6: x,c,any_=y,d,True; break
        if not any_:
            step*=.5
            if step.max()<.4: break
    return x,c
def fit(gun_solid,h,spot,base,k,near=None):
    """The shape, and the palm's place, of one spot; `base` its starting shape; `near`: how a hand of nearly this size closed there."""
    M,start=h.place(spot['point'],spot['fingers'],spot['palm']); start=start+np.array(spot.get('want',spot['at']),float); asd=list(base['aside']); lim=spot.get('close',.5); bend=[]
    holds=bool(spot.get('reach')); goal=np.array(spot['reach'],float) if holds else None
    def deep(at): return min(seg(gun_solid,P[j],P[j+1],RAD[i][j]*k) for i in range(1 if holds else 0,4) for P in[h.finger(i,[2.,4.,2.],asd[i],M,at)[0]] for j in range(3))
    def down(at):
        """The palm comes down on the gun; where a finger would start inside it, it gives way, back or along towards the little finger."""
        if not spot.get('lay',True): return at-M@h.F[:,1]*1.6*(k-1)  # a bigger hand is thicker
        at=lay(h,gun_solid,at,M,k,most=12. if 'want' in spot else 7.); now=deep(at); was=at
        for _ in range(9):
            if now>-.35 or np.linalg.norm(at-was)>=(.9*k if holds else 3.): break
            now,at=max(((deep(p),p) for p in((at-M@h.F[:,1]*.35,at-M@(h.F[:,1]+h.across*.4)*.3) if holds else (at-M@h.F[:,1]*.35,at-M@h.across*.35,at-M@(h.F[:,1]+h.across)*.25))),key=lambda q:q[0])
        return at
    full=1 if spot.get('close',.5)>=1 else lim
    def shut(i,at):
        """One finger closed; one that meets the trigger guard leans aside to get under it. (how far it stays off, bends, lean)"""
        best=None
        for a in((asd[i],asd[i]-7,asd[i]-14) if holds else (asd[i],)):
            b=close(h,gun_solid,i,M,at,k,full,a,bool(spot.get('bar'))); P=h.finger(i,b,a,M,at)[0]; g=sum(min(3.,abs(seg(gun_solid,P[j],P[j+1],RAD[i][j]*k,3,.4))) for j in(1,2)) if holds else 0
            if best is None or g+.04*(asd[i]-a)<best[0]: best=(g+.04*(asd[i]-a),b,a)
            if best[0]<.5: break
        return best
    def pad(x,at): P,T=h.finger(0,x[:3],x[3],M,at); return P,P[2]*.45+P[3]*.55+(T[2]@h.F[:,1])*.62*k
    def trigger(at,starts,rounds=60):
        """The index finger's pad on the trigger."""
        def cost(x):
            P,p=pad(x,at); pen=sum(max(0,-seg(gun_solid,P[j],P[j+1],RAD[0][j]*k*.7)) for j in(0,1)); return ((p-goal)**2).sum()+6*pen*pen+.0004*((x[2]-.55*x[1])**2)+.0006*x[3]**2
        return min((descend(cost,s,(8,8,6,4),(-5,0,0,-14),(85,100,60,16),rounds) for s in starts),key=lambda q:q[1])
    if holds:
        # Up or down the grip until the index finger lies on the trigger and the others just under its guard.
        best=None
        for up in((-1.4,-.7,0,.7,1.4) if 'upto' in spot else np.arange(-1.6-8*max(0,k-1),4.1,.7) if spot.get('slide',True) else (0,)):
            for on in(0,1.2,2.4) if spot.get('lay',True) and spot.get('slide',True) else (0,):
                p=down(start+M@h.across*up+M@h.F[:,0]*on); x,c=trigger(p,((15,25,12,2),),25); c+=2.5*max(0,-deep(p)-.35)**2+.6*sum(shut(i,p)[0] for i in(1,2))+.05*abs(up)+.1*on+(1.2*min(3.,abs(gun_solid.gap(p+M@((h.t[1]+h.f[0][0])*.5-h.palm))-.8*k)) if spot.get('high') else 0)+.6*max(0,gun_solid.gap(p)-.6)
                if best is None or c<best[0]: best=(c,p)
        at=best[1]
    else: at=down(start)
    for i in range(4):
        if i==0 and spot.get('reach'):
            x,_=trigger(at,((15,25,12,2),(40,50,20,0),(5,60,30,4))); bend+=list(x[:3]); asd[0]=float(x[3])
        else: _,b_,asd[i]=shut(i,at); bend+=b_
    # What closed on nothing goes along with its neighbours.
    t0=np.array(base['thumb'],float)
    goal=np.array(spot['press'],float) if spot.get('press') else None
    if goal is None and spot.get('thumbAlong') is not None:  # along the near side, pointing ahead
        root=h.thumb(t0.reshape(3,2),M,at)[0][0]; long_=sum(np.linalg.norm(h.t[j+1]-h.t[j]) for j in range(3))
        for up in(1.4,1.,2.,.6):
            goal=ray(gun_solid,(root[0]+.88*long_,-20,spot['thumbAlong']+up),(0,1,0))
            if goal is not None: break
    fing=[h.finger(i,bend[3*i:3*i+3],asd[i],M,at)[0] for i in range(2)]; seen={}
    def tc(x):
        k_=tuple(np.round(x,3)); 
        if k_ not in seen: seen[k_]=tc_(x)
        return seen[k_]
    def tc_(x):
        P,T=h.thumb(x.reshape(3,2),M,at); c=.0012*(((x-t0)/1.)**2).sum()
        for j in range(3):
            for t in((.35,.7,1.) if j<2 else(.3,.6,1.)):
                g=gun_solid.gap(P[j]+(P[j+1]-P[j])*t)-TRAD[j]*k*.92; c+=14*g*g if g<0 else (.22*min(g,2.5)**2 if j==2 and goal is None else 0)
        if goal is not None: c+=((P[2]*.4+P[3]*.6+(T[2]@h.F[:,1])*.5*k-goal)**2).sum()
        # not into the palm and the fingers
        for i in range(2):
            b=fing[i]
            for p in(P[2]*.5+P[3]*.5,P[3]):
                for j in range(3):
                    a=b[j]; d=b[j+1]-a; t=min(1,max(0,(p-a)@d/(d@d))); g=np.linalg.norm(p-a-d*t)-(TRAD[2]+RAD[i][j])*k*.9
                    if g<0: c+=5*g*g
        return c
    x,_=min((descend(tc,s,(8,)*6,(-18,-30,-6,-6,-10,-3),(50,60,55,8,70,3)) for s in((np.array(near['thumb'],float),) if near else())+(t0,t0+np.array([10,14,0,0,0,0]),t0+np.array([-6,-14,0,0,0,0]),t0+np.array([15,-20,10,0,10,0]),np.array([-12.,-26,10,0,10,0]),np.array([5.,-28,30,0,30,0]),np.array([20.,30,5,0,5,0]))),key=lambda q:q[1])
    if near and np.abs(x-near["thumb"]).max()>14:  # hands between two sizes are drawn between their shapes: they must be of one kind
        y,c=descend(tc,np.array(near['thumb'],float),(8,)*6,(-18,-30,-6,-6,-10,-3),(50,60,55,8,70,3)); x=y if c<tc(x)+2 else x
    P=[h.finger(i,bend[3*i:3*i+3],asd[i],M,at)[0] for i in range(4)]
    if spot.get('reach'):
        P0,T0=h.finger(0,bend[:3],asd[0],M,at); spot['off']=float(np.linalg.norm(P0[2]*.45+P0[3]*.55+(T0[2]@h.F[:,1])*.62*k-np.array(spot['reach'],float)))
    worst=min(seg(gun_solid,P[i][j],P[i][j+1],RAD[i][j]*k) for i in range(4) for j in range(3))
    return dict(bend=[round(float(b),1) for b in bend],aside=[round(float(a),1) for a in asd],thumb=[round(float(t),1) for t in x]),[round(float(v),2) for v in at-np.array(spot['point'],float)],worst
