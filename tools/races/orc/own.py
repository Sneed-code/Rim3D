"""What makes one woman herself, laid on after the measures: MakeHuman's own shapes of head, cheek and jaw, and the bridge of the nose as a broad soft back
instead of a blade: flat top, round shoulders, running out into the cheek. OWN python3 own.py f0 .. (called by soft.py)"""
import numpy as np,lab as L,ref,solve as Q,faces as F,rails as RA,fitface as FF,nose,inner,head as h
from scipy.interpolate import LinearNDInterpolator as LI
S=L.S; b=lambda n,w:{'l-'+n:w,'r-'+n:w}
CHAR=dict(
 f0={'head-oval':.55,**b('cheek-bones-incr',.5),'mouth-scale-horiz-incr':.25,'mouth-lowerlip-volume-incr':.2,'chin-width-decr':.25},
 f1={'head-square':.55,**b('eye-scale-incr',.25),**b('cheek-volume-incr',.25),'mouth-scale-horiz-incr':.3,'chin-width-incr':.3,'nose-scale-vert-decr':.3,'mouth-upperlip-volume-incr':.2},
 f2={'head-rectangular':.7,**b('cheek-volume-decr',.3),**b('cheek-bones-incr',.8),'mouth-scale-horiz-incr':.55,'chin-width-incr':.5,'chin-prominent-incr':.3,'nose-scale-horiz-incr':.3,'chin-height-incr':.3},
 f3={'head-round':.8,**b('cheek-volume-incr',.55),'mouth-scale-horiz-incr':.4,'mouth-upperlip-volume-incr':.6,'mouth-lowerlip-volume-incr':.6,'nose-scale-horiz-incr':.5,'chin-height-decr':.35,**b('eye-trans-out',.35)},
 f4={'head-invertedtriangular':.6,**b('cheek-volume-decr',.35),**b('cheek-bones-incr',.6),'nose-scale-vert-incr':.35,'nose-scale-horiz-decr':.45,'chin-width-decr':.5,'chin-height-incr':.35,**b('eye-corner1-up',.35),'mouth-scale-horiz-decr':.1})
#        half width of the bridge's foot at the eyes and over the wings (px of f0), share that is flat
BRIDGE=dict(f0=(15,20,1.15,1.35),f1=(16,21,1.25,1.45),f2=(18,23,1.45,1.6),f3=(18.5,24,1.5,1.7),f4=(15,18,1.25,1.3))
BALL=dict(f0=(9,1.),f1=(10,1.2),f2=(12,1.3),f3=(12.5,1.5),f4=(8,.8))
def bridge(q,f):
    H=f.h; g=H['wing'][0]/22.4; q=q.copy(); x,y,z=q.T; tip=min(H['mid']['nose'],key=lambda a:a[0]); zt=f.side(*tip)[2]; zg=f.z(H['brow'][0][1]+4); mid=np.unique(np.r_[RA.path(FF.IDS['fore_hi'],FF.IDS['glab'],RA.MID)[-4:],RA.path(FF.IDS['glab'],FF.IDS['tip'],RA.MID)]); mid=mid[np.argsort(z[mid])]; ym=lambda v:np.interp(v,z[mid],y[mid])
    skin=(~nose.HOLE)&(~h.EARS)&(y<ym(z)+.045)&(abs(x)<.05)&(z>zt-.01)&(z<zg+.03)
    for r,i in inner.SETS: skin&=~i
    k=np.nonzero(skin&(x>-1e-6))[0]; far=LI(np.c_[x[k],z[k]],y[k]); w0,w1,t0,t1=BRIDGE[f.name]; t=np.clip((z-zt)/(zg-zt),0,1); W=np.interp(t,[0,.25,.75,1],[w1*1.05,w1,w0,w0*1.5])/f.k*1.0; fl=np.interp(t,[0,.30,.6,1],[t1,t1*.85,t0,t0]); yc=far(np.c_[W,z]); u=abs(x)/W; s=np.sin(np.pi/2*np.clip(u,0,1)**fl)**2; new=ym(z)+(yc-ym(z))*s
    row=np.clip((z-zt+.0045)/.004,0,1)*np.clip((zg+.004-z)/.010,0,1); m=skin&(u<1)&np.isfinite(new); d=np.where(m,(np.where(m,new,0)-y)*row,0); q[:,1]+=d
    bx,by=BALL[f.name]; r=np.exp(-(abs(x)/(bx/f.k))**2.4-((z-zt+.001)/.0075)**2)*skin; q[:,1]-=.0016*by*r; q[:,0]*=1+.10*by*np.exp(-(abs(x)/.012)**2-((z-zt)/.008)**2)*skin
    w=skin*np.clip((z-zt+.004)/.004,0,1)*np.clip((zg+.008-z)/.010,0,1)*(abs(x)<.024)
    for _ in range(2): q+=.5*(L.H.smooth(q,1)-q)*w[:,None]
    return q
def ears(q,lobe=.0085,sharp=.80):
    "ends in a point, not in a cut; a round lobe that joins the cheek"
    q=q.copy()
    for sg in(1,-1):
        e=np.nonzero(h.EARS&(q[:,0]*sg>0))[0]; p=q[e]; root=p[np.argsort(abs(p[:,0]))[:40]].mean(0); T=p[np.argmax(np.linalg.norm(p-root,axis=1))]; ax=T-root; Ln=np.linalg.norm(ax); ax/=Ln; t=(p-root)@ax/Ln
        g=np.linspace(sharp-.1,1,9); c=np.array([p[abs(t-a)<.05].mean(0) for a in g]); tip=c[-1]+ax*.006; c[-1]=tip; k=np.clip((t-sharp)/(1-sharp),0,1); cc=np.stack([np.interp(t,g,c[:,i]) for i in range(3)],1); p=cc+(p-cc)*(1-.99*k**1.15)[:,None]
        lo=p[np.argmin(p[:,2])]; C=lo+np.array([-.002*sg,0,.0075]); d=np.linalg.norm((p-C)[:,1:],axis=1); r=p-C; low=np.exp(-(np.maximum(d-.004,0)/.008)**2)*np.clip((C[2]+.004-p[:,2])/.006,0,1); f=np.maximum(lobe/np.maximum(d,.004),1); p[:,1:]+=r[:,1:]*((np.minimum(f,2.2)-1)*low*.8)[:,None]
        q[e]=p
    return q
def shape(P,n):
    f=F.Face(n); q,A=L.pose(P,ref.turns(P)); q=q[:S]; o=q.copy(); d=np.zeros((L.NV,3))
    for t,w in CHAR[n].items(): d+=L.H.target(t,w)
    d=Q.sym(L.B.metres(d)[:S]); d*=(~h.EARS)[:,None]*np.clip((f.y(f.h['root']+16)-q[:,1])/.03,0,1)[:,None]*np.clip((q[:,2]-f.z(f.h['eye']+130))/.02,0,1)[:,None]; q=ears(bridge(q+d,f))
    P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],Q.sym(q-o)); return P
def onlyears(P):
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],Q.sym(ears(q)-q)); return P
