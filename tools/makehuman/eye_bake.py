"""The turned eye as a picture on the shell (what the eye material works out per pixel), for films without Unreal."""
import sys,numpy as np; from scipy.ndimage import map_coordinates,gaussian_filter
sys.path[:0]=['/home/user/rim3d/tools/makehuman','/home/user/rim3d/tools/kin']; import eye_turn as E; import eyes
S=.0564*1.03; N=880
ss=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
g=(np.arange(N)+.5)/N; UU,VV=np.meshgrid(g,g); RAW=np.stack([UU-.5,VV-.5],-1)*2*S+E.SHELL
def disc(uv): return (uv-E.SHELL)/(2*S)+.5
class Eye:
    def __init__(s,kin,inner,outer,pupil,wide,seed=3):
        s.kin=kin; s.k=1.95 if kin else 1.; n=900; a=np.linspace(-1.08,1.08,n); X,Y=np.meshgrid(a,a); s.q=np.stack([X,Y],-1); s.io=(inner,outer); s.p,s.w=pupil,wide; s.c={}
        r=np.random.default_rng(seed); m=600; f=lambda x:gaussian_filter(r.normal(size=(m,m)),x); w=[abs(f(x)/f(x).std()) for x in(5,9,16)]; s.v=np.clip(1-np.minimum(w[0]*2.2,1),0,1)*.45+np.clip(1-np.minimum(w[1]*3.2,1),0,1)*.8+np.clip(1-np.minimum(w[2]*6,1),0,1); s.v=gaussian_filter(s.v,.7)
    def iris(s,open_):
        k=round(float(open_)*40)
        if k not in s.c: t=k/40; s.c[k]=eyes.iris(s.q,*s.io,tuple(a+(b-a)*t for a,b in zip(s.p,s.w))).astype('f4')
        return s.c[k]
    def bake(s,side,yaw,pitch,verge,open_):
        "colour (linear) and height of the clear dome (cm)"
        uv=E.look(RAW,side,np.radians(yaw+side*verge),np.radians(pitch)); d=(uv-E.CENTRE[side])/(E.IRIS_R*s.k); r=np.hypot(d[...,0],d[...,1]); L=.10*side if s.kin else .128*side
        c,sn=np.cos(L),np.sin(L); q=np.stack([d[...,0]*c+d[...,1]*sn,d[...,0]*sn-d[...,1]*c],-1); I=s.iris(open_); n=I.shape[0]; at=[(q[...,1]/1.08*.5+.5)*n-.5,(q[...,0]/1.08*.5+.5)*n-.5]; ir=np.stack([map_coordinates(I[...,k],at,order=1,mode='nearest') for k in range(3)],-1)
        if s.kin: w=ss(1.,1.6,r)[...,None]; w=np.array([.02,.013,.009])*(1-w)+np.array([.13,.075,.055])*w; m=ss(1.02,.985,r)
        else:
            R=np.hypot(*np.moveaxis(uv-E.CENTRE[side],-1,0))/.28; v=map_coordinates(s.v,[(uv[...,1]%1)*600,(uv[...,0]%1)*600],order=1,mode='wrap'); w=np.array([.56,.49,.445])*(1-.10*R[...,None]); w=w*(1-np.clip(v*ss(.42,.95,R)*.34,0,1)[...,None]*np.array([.15,.75,.8])); w=w*(1-ss(.55,1.,R)[...,None]*np.array([.12,.30,.30])); m=ss(1.05,.93,r)
        return (w*(1-m[...,None])+ir*m[...,None]).astype('f4'),(.075*np.clip(1-(r/1.12)**2,0,1)**1.5*(.6 if s.kin else 1)).astype('f4')
def shell(co,lv,ls,uv):
    "the shell of both eyes drawn in to the ball: points, faces, uv per corner, by side"
    uv=uv.astype(float).copy(); uv[:,1]=1-uv[:,1]; st=np.r_[0,np.cumsum(ls)]; ok=np.hypot(*(uv-E.SHELL).T)<.07; out={}
    vr=np.zeros(len(co)); vr[lv]=np.hypot(*(uv-E.SHELL).T)
    for sg in(1,-1):
        F=[lv[a:b] for a,b in zip(st[:-1],st[1:]) if ok[a:b].all() and co[lv[a],0]*sg>0]; C=[uv[a:b] for a,b in zip(st[:-1],st[1:]) if ok[a:b].all() and co[lv[a],0]*sg>0]; i=np.unique(np.concatenate(F)); new=np.full(len(co),-1); new[i]=np.arange(len(i)); P=co[i].astype(float); F=[tuple(int(x) for x in new[f]) for f in F]
        nr=np.zeros_like(P)
        for f in F: n=np.cross(P[f[1]]-P[f[0]],P[f[-1]]-P[f[0]]); nr[list(f)]+=n/np.linalg.norm(n)
        nr/=np.linalg.norm(nr,axis=1)[:,None]; P=P-nr*(np.interp(vr[i],E.SHELL_R,E.SHELL_OVER)*.01)[:,None]; out[sg]=(P,F,disc(np.concatenate(C)))
    return out
if __name__=='__main__':
    from PIL import Image; import time
    f=lambda x:(np.clip(np.where(x<.0031308,x*12.92,1.055*np.clip(x,1e-9,None)**(1/2.4)-.055),0,1)*255).astype('u1')
    H=Eye(False,(.20,.11,.045),(.075,.055,.03),(.36,.36),(.62,.62)); K=Eye(True,(.40,.20,.03),(.35,.12,.015),(.66,.17),(.72,.55)); t=time.time()
    a=[H.bake(1,*x)[0] for x in((0,0,0,0),(25,-10,0,0),(-25,10,0,1))]+[K.bake(1,*x)[0] for x in((0,0,0,0),(25,-10,0,.5),(-25,10,0,1))]; print(time.time()-t)
    Image.fromarray(np.vstack([np.hstack([f(x) for x in a[:3]]),np.hstack([f(x) for x in a[3:]])])).resize((1500,1000)).save('/home/user/eye/bake.png')
