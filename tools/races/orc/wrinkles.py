"""The fine lines of any face, by one rule from its own marks (corners of eyes and mouth, brow, wings of the nose, chin), so any race's head can wear them:
under the eyes, crow's feet, forehead, frown, beside nose and mouth, on lips, chin and neck. Each line wanders, breaks off and is its own depth, and no side is the other's mirror."""
import numpy as np
def families(h,men=False):
    "front lines, side lines: (points, width px, depth mm)"
    ei,eo,ll=[np.array(h[k][:2],float) for k in('eye_in','eye_out','lid_low')]; w=np.array(h['wing'][:2],float); c=np.array(h['low'][-1][:2],float); br=[np.array(b[:2],float) for b in h['brow']]; le=h['lowedge'][0][1]; ch=h['mid']['chin'][-3][1]-np.interp(h['mid']['chin'][-3][1]-370,*np.array(h['off'],float).T) if 'off' in h else None
    if ch is None: ch=le+45
    F=[]; add=lambda p,r,d:F.append(([tuple(np.asarray(q,float)) for q in p],r,d))
    for i in range(7):    # bags and the lines that run from the inner corner over the cheek
        t=i/6; add([ei+[1+1.5*i,4+2.2*i],ei+[10+2*i,8+3.2*i],ll+[6+2.5*i,9+4*i],eo+[2+1.5*i,7+3.6*i]],1.0+.25*(i==0),-(.55-.32*t))
    for i,a in enumerate((-38,-20,-4,12,28,44)):    # crow's feet
        a=np.radians(a); d=np.array([np.cos(a),np.sin(a)]); L=(9,14,17,17,14,10)[i]; add([eo+d*3,eo+d*(3+L*.5)+[0,-.6],eo+d*(3+L)+[0,.6+.8*(a>0)*2]],.95,-.42)
    top=min(b[1] for b in br)-12
    for i in range(6):    # forehead
        y=top-8.5*i; add([(0,y+1.5),(14,y-.5),(30,y-2.),(46+3*(i%2),y+1.5)],1.35,-(.50-.05*i))
    x=br[0][0]; y=br[0][1]
    add([(x*.55,y-6),(x*.62,y+3),(x*.5,y+11)],1.4,-.75); add([(x*.95,y-9),(x*.90,y-2)],1.2,-.45); add([(0,y+9),(x*.5,y+8),(x*.8,y+5)],1.3,-.55); add([(0,y+14),(x*.45,y+13)],1.1,-.35); add([(3,y+20),(7,y+18)],1.,-.25)
    for i in range(4):    # over and under the lid
        add([ei+[4,-6-2.6*i],ll+[-2,-17-2.*i],eo+[-2+2*i,-7-2.2*i]],.95,-(.42-.06*i))
    wx,wy=w; add([(wx-2.5,wy-13),(wx+.6,wy-8.5),(wx+1.8,wy-2),(wx+.6,wy+3.5),(wx-3,wy+5)],1.35,-1.2)
    n=w+[1.5,-3]; m=c+[5.5,-2]
    add([n+[1.5,3],(n+m)/2+[.8,1.5],m],*((1.7,-.85) if men else (1.3,-.45)))
    for i in range(1,5 if men else 2): add([n+[2.6*i,4*i],(n+m)/2+[1+3.2*i,3*i],m+[1.5+2.6*i,3+2.5*i]],1.,-(.42-.06*i))
    for i in range(5 if men else 0): add([w+[4+4*i,-10+2*i],w+[9+5*i,-2+5*i],w+[11+6*i,8+6*i]],.95,-.26)     # cheek
    add([c+[-.5,.5],c+[3,2.5],c+[4,8]],1.3,-.6); add([c+[3,0],c+[8,8],c+[7,18]],1.,-.35); add([c+[7,2],c+[13,13],c+[12,26]],1.,-.28)
    for i in range(4 if men else 2): y=le+6+5*i; add([(1,y+i),(8,y-.5*i),(17+2*i,y+2.5)],1.,-(.42-.06*i))    # under the lip, chin
    for i in range(4): r=5+3.6*i; q=np.radians([200,250,300,350]); add([(9+r*np.cos(a),ch-19+r*.8*np.sin(a)) for a in q],.95,-.26)
    if not men:
        for i in range(5): add([(2+3*i,le+1.5),(2.4+3.1*i,le+4.5)],.8,-.2)
    for i in range(9): X=1.5+3.4*i; add([(X,h['peak'][1]-2 if 'peak' in h else h['up'][0][1]-10),(X*1.06,h['up'][0][1]-7-6*(1-i/9))],.8,-.22)
    S=[]; col=h.get('root',0)
    return F
def neck(h):
    F=[]; b=h['eye']+h.get('k',1300)*.128
    for i in range(7): y=b+13*i; F.append(([(0,y+5),(20,y+3),(42,y-3),(62,y-11)],1.4,-(.55-.03*i)))
    return F
def depth(xy,T,w,p,noise,seed=9):
    "metres, <0 in the lines. xy: half width and row, p: the place in space (left and right differ), w: where"
    wx=noise(p,.010,seed,3)*1.5+noise(p,.032,seed+1,1)*2.; wy=noise(p,.010,seed+2,3)*1.+noise(p,.032,seed+3,1)*2.; q=xy+np.c_[wx,wy]; o=np.zeros(len(xy),'f4'); ok=np.nonzero(w>.02)[0]; Q=q[ok]; Q0=(xy+(q-xy)*.22)[ok]; m=np.zeros(len(ok),'f4')
    br=noise(p,.0075,seed+4,2)[ok]; dp=noise(p,.020,seed+5,2)[ok]
    for i,(pts,r,h) in enumerate(T):
        a=np.array(pts,float); Z=Q0 if h<=-.7 else Q; i_=np.nonzero(((Z>a.min(0)-5*r)&(Z<a.max(0)+5*r)).all(1))[0]
        if not len(i_): continue
        x=Z[i_]; d=np.full(len(x),1e9); t=np.zeros(len(x)); n=len(a)-1
        for j in range(n):
            e=a[j+1]-a[j]; u=np.clip(((x-a[j])@e)/max(e@e,1e-9),0,1); dd=np.linalg.norm(x-a[j]-u[:,None]*e,axis=1); s=dd<d; d=np.where(s,dd,d); t=np.where(s,(j+u)/n,t)
        end=np.clip(np.minimum(t*5+.35,(1-t)*3.2),0,1); k=np.clip(.75+.9*dp[i_]+.8*br[i_],0,1.3) if h>-.7 else 1.; g=np.exp(-(d/r)**2)-.32*np.exp(-((d-2.1*r)/r)**2); v=g*h*end*k; m[i_]=np.where(np.abs(v)>np.abs(m[i_]),v,m[i_]) 
    o[ok]=m*w[ok]; return o*.001
