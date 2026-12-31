"a rounded bridge and tip out of a thin one, and the nostrils' insides behind their rims"
import numpy as np,lab as L,ref,solve as Q,fitface as FF,inner,rails as RA
S=L.S; B0=FF.BASE; Q_NB=inner.nb; HOLE=np.zeros(S,bool)
if ref.SEX=='f':
    t=B0[FF.IDS['tip']]; HOLE=(np.load('nostril_f.npy')|inner.SETS[2][1])&(np.abs(B0[:,0])<.032)&(B0[:,2]<t[2]+.012)&(B0[:,2]>t[2]-.028)&(B0[:,1]<t[1]+.075)
TUBE=(np.load('nostril_f.npy') if ref.SEX=='f' else np.zeros(S,bool))&(np.abs(B0[:,0])>.003)&(np.abs(B0[:,0])<.022)&(B0[:,2]>B0[FF.IDS['tip'],2]-.013)&(B0[:,2]<B0[FF.IDS['tip'],2]+.014)&(B0[:,1]<B0[FF.IDS['tip'],1]+.045)
#            how much wider the bridge and the tip get
OWN=dict(f0=(.75,1.0),f1=(.8,1.1),f2=(1.05,1.4),f3=(.85,1.4),f4=(.5,.8))
def full(q,face):
    H=face.h; q=q.copy(); x,y,z=q.T; nb=H['mid']['nose']; tX,tR=min(nb,key=lambda a:a[0]); tz=face.side(tX,tR)[2]; ze=face.z(H['eye']); mid=np.unique(np.r_[RA.path(FF.IDS['fore_hi'],FF.IDS['glab'],RA.MID)[-3:],RA.path(FF.IDS['glab'],FF.IDS['tip'],RA.MID),RA.path(FF.IDS['tip'],FF.IDS['subnas'],RA.MID)[:3]]); mid=mid[np.argsort(z[mid])]
    ym=np.interp(z,z[mid],y[mid]); a,b=OWN[face.name]; dep=np.exp(-(np.clip(y-ym,0,1)/.0065)**2)*(np.abs(x)<.03)*(~HOLE)*(~FF.h.EARS)
    br=np.clip((z-tz-.004)/.008,0,1)*np.clip((ze+.012-z)/.016,0,1); tp=np.exp(-((z-tz+.001)/.009)**2)
    f=1+dep*(a*br+b*tp*(1-.6*br)); q[:,0]=x*f
    w=dep*np.clip(br+tp,0,1); s=q.copy()
    for _ in range(3): s=L.H.smooth(s,1)
    d=(s-q)*w[:,None]; d[:,0]=0; m=np.interp(z,z[mid],d[mid,1]); d[:,1]-=m*w; q+=.8*d; return holes(q)
N0=Q.normals(B0); OUT=(~HOLE)&(N0[:,1]<-.05)&(np.abs(B0[:,0])<.05)&(B0[:,1]<B0[FF.IDS['tip'],1]+.05)&(np.abs(B0[:,2]-B0[FF.IDS['tip'],2])<.06)
for _r,_i in inner.SETS: OUT&=~_i
def holes(q,deep=.0035):
    "what is inside stays behind the skin in front of it"
    from scipy.spatial import cKDTree
    q=q.copy(); o=np.nonzero(OUT)[0]; i=np.nonzero(HOLE)[0]; d,j=cKDTree(q[o][:,[0,2]]).query(q[i][:,[0,2]],k=5); y=q[o][:,1][j].max(1)+deep; q[i,1]=np.maximum(q[i,1],y); return q
if __name__=='__main__': print(HOLE.sum())
