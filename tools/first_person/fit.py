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
    def __init__(s,r,side):  # r: rest() rows, side 0 left 1 right
        b=1+side*24; s.w=r[b+3]; s.f=[r[b+4+4*i:b+8+4*i] for i in range(4)]; s.t=r[b+20:b+24]; al=s.f[1][0]-s.w; ac=s.f[0][0]-s.f[3][0]; s.across=ac/np.linalg.norm(ac)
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
        d=p-np.array(h[0]); n=np.array(h[1]); return h[3] if d@n>=0 or h[3]<1e-4 else -h[3]
RAD=((.86,.76,.68),(.9,.8,.7),(.86,.76,.66),(.76,.68,.6)); TRAD=(1.15,.95,.8)
def seg(solid,a,b,r,n=5,first=.25): return min(solid.gap(a+(b-a)*t)-r for t in np.linspace(first,1,n))
def lay(h,solid,at,M,k,far=3.,most=7.):
    """The palm comes down on the gun along its own normal."""
    n=M@h.F[:,1]; u=M@h.F[:,0]; s=M@h.across; pts=[(np.zeros(3),.15*k)]+[(u*a*k+s*b*k-n*.0,.25*k) for a in(-2.2,0,2.2) for b in(-2.4,0,2.4)]
    p=at-n*far; moved=0
    while moved<most:
        if min(solid.gap(p+q)-r for q,r in pts)<=0: return p-n*.08
        p=p+n*.1; moved+=.1
    return at
def close(h,solid,i,M,at,k,limit,aside):
    b=[2.,4.,2.]; step=(2.,2.4,1.5); lim=[88*limit,100*limit,62*limit]; free=[0,1,2]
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
def fit(gun_solid,h,spot,base,k):
    """The shape, and the palm's place, of one spot; `base` its starting shape."""
    M,at=h.place(spot['point'],spot['fingers'],spot['palm']); at=at+np.array(spot.get('want',spot['at']),float)
    if spot.get('lay',True): at=lay(h,gun_solid,at,M,k)
    asd=list(base['aside']); lim=spot.get('close',.5); bend=[]
    for i in range(4):
        if i==0 and spot.get('reach'):
            goal=np.array(spot['reach'],float)
            def cost(x):
                P,T=h.finger(0,x[:3],x[3],M,at); pad=P[2]*.45+P[3]*.55+(T[2]@h.F[:,1])*.62*k; pen=sum(max(0,-seg(gun_solid,P[j],P[j+1],RAD[0][j]*k*.7)) for j in(0,1)); return ((pad-goal)**2).sum()+6*pen*pen+.0004*((x[2]-.55*x[1])**2)+.0006*x[3]**2
            x,_=min((descend(cost,s,(8,8,6,4),(-5,0,0,-14),(85,100,60,16)) for s in((15,25,12,2),(40,50,20,0),(5,60,30,4))),key=lambda q:q[1]); bend+=list(x[:3]); asd[0]=float(x[3])
        else: bend+=close(h,gun_solid,i,M,at,k,1 if spot.get('close',.5)>=1 else lim,asd[i])
    # What closed on nothing goes along with its neighbours.
    t0=np.array(base['thumb'],float)
    goal=np.array(spot['press'],float) if spot.get('press') else None
    fing=[h.finger(i,bend[3*i:3*i+3],asd[i],M,at)[0] for i in range(2)]; seen={}
    def tc(x):
        k_=tuple(np.round(x,3)); 
        if k_ not in seen: seen[k_]=tc_(x)
        return seen[k_]
    def tc_(x):
        P,T=h.thumb(x.reshape(3,2),M,at); c=.0012*(((x-t0)/1.)**2).sum()
        for j in range(3):
            for t in((.5,1.) if j<2 else(.35,.7,1.)):
                g=gun_solid.gap(P[j]+(P[j+1]-P[j])*t)-TRAD[j]*k*.92; c+=8*g*g if g<0 else (.22*min(g,2.5)**2 if j==2 and goal is None else 0)
        if goal is not None: c+=((P[2]*.4+P[3]*.6+(T[2]@h.F[:,1])*.5*k-goal)**2).sum()
        # not into the palm and the fingers
        for i in range(2):
            b=fing[i]
            for p in(P[2]*.5+P[3]*.5,P[3]):
                for j in range(3):
                    a=b[j]; d=b[j+1]-a; t=min(1,max(0,(p-a)@d/(d@d))); g=np.linalg.norm(p-a-d*t)-(TRAD[2]+RAD[i][j])*k*.9
                    if g<0: c+=5*g*g
        return c
    x,_=min((descend(tc,s,(8,)*6,(-18,-30,-6,-6,-10,-3),(50,60,55,8,70,3)) for s in(t0,t0+np.array([10,14,0,0,0,0]),t0+np.array([-6,-14,0,0,0,0]))),key=lambda q:q[1])
    P=[h.finger(i,bend[3*i:3*i+3],asd[i],M,at)[0] for i in range(4)]
    worst=min(seg(gun_solid,P[i][j],P[i][j+1],RAD[i][j]*k) for i in range(4) for j in range(3))
    return dict(bend=[round(float(b),1) for b in bend],aside=[round(float(a),1) for a in asd],thumb=[round(float(t),1) for t in x]),[round(float(v),2) for v in at-np.array(spot['point'],float)],worst
