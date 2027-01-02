"""The last hand on a woman's head: the nose as round forms joined (ball, wings, bridge, columella), full lips, the planes of cheek, jaw and chin,
and what sets the five apart. Starts from soft.py's heads (old/face_<n>). SEX=f python3 sculpt.py f0 .. -> face_<n>.npy, clay sheets c_<n>.png"""
import sys,numpy as np,lab as L,ref,solve as Q,faces as F,rails as RA,fitface as FF,nose,inner,folds,head as h,soft,groove
S=L.S; from scipy.spatial import cKDTree as KT
#        ball, wing (radius px of f0's picture), wing's half width by the measure, bridge half width at the eyes and over the ball, tip up, wing height
NOSE=dict(f0=dict(ball=10.5,wing=9,w=1.0,br=(8,8.5),up=0,wr=0),
 f1=dict(ball=11.5,wing=8.8,w=.98,br=(9,9),up=3.0,wr=-1),
 f2=dict(ball=13,wing=10.5,w=1.08,br=(10.5,11),up=0,wr=0),
 f3=dict(ball=13.5,wing=11,w=1.10,br=(9.5,10.5),up=1.,wr=0),
 f4=dict(ball=9.2,wing=8,w=.92,br=(7,7),up=-1.5,wr=0))
#        cheekbone, hollow, jaw muscle, chin ball, brow, lids' bag; jaw width, chin width, face length, lips up/low mm, mouth width
WHO=dict(f0=dict(zyg=1.1,hol=1.0,mas=.9,chin=1.,brow=.9,jaw=.965,cw=1.2,len=1.0,up=1.0,lo=1.0,mw=.95),
 f1=dict(zyg=.7,hol=.45,mas=.6,chin=.8,brow=.5,jaw=.965,cw=1.2,len=.965,up=.8,lo=1.,mw=.93),
 f2=dict(zyg=1.2,hol=1.1,mas=1.15,chin=1.4,brow=1.7,jaw=.955,cw=1.2,len=1.02,up=.9,lo=.9,mw=.97),
 f3=dict(zyg=1.1,hol=.35,mas=.8,chin=.9,brow=.9,jaw=.985,cw=1.2,len=.96,up=1.5,lo=1.5,mw=.97),
 f4=dict(zyg=1.6,hol=1.7,mas=.7,chin=1.1,brow=1.2,jaw=.95,cw=1.0,len=1.035,up=.6,lo=.6,mw=.97))
STROKE=dict(zyg=[([(50,214),(74,205)],8.5,4.0)],hol=[([(68,234),(54,252),(45,268)],9,-6.0)],mas=[([(74,250),(65,274)],8,3.2)],chin=[([(0,296),(13,295)],10,2.8),([(16,284),(24,290)],6,-1.6),([(0,281),(14,280)],4,-1.4)],
 brow=[([(12,164),(34,160),(58,162)],6,2.0),([(0,160),(0,174)],3.5,-1.2)])
def ell(p,c,r): r=np.array(r,float); q=(p-c)/r; n=np.linalg.norm(q,axis=1); m=np.linalg.norm(q/r,axis=1); return n*(n-1)/np.maximum(m,1e-9)
def cap(p,a,b,ra,rb): a,b=np.array(a,float),np.array(b,float); u=np.clip(((p-a)@(b-a))/((b-a)@(b-a)),0,1); return np.linalg.norm(p-a-u[:,None]*(b-a),axis=1)-(ra+u*(rb-ra))
def smin(a,b,k): t=np.clip(.5+.5*(b-a)/k,0,1); return b+(a-b)*t-k*t*(1-t)
def carryrow(n):
    a,b=F.HEADS['f0'],F.HEADS[n]; r=lambda H:[H['eye']-60,H['brow'][1][1],H['eye'],H['wing'][1],H['low'][0][1],H['lowedge'][0][1],H['eye']+H['k']*.104]; return a,b,r(a),r(b)
def noseform(n,f):
    "distance (px of this head) to the nose wanted, of points (|half width|, row, depth behind the tip)"
    H=f.h; o=NOSE[n]; g=H['k']/F.HEADS['f0']['k']; m=H['mid']['nose']; X0=min(a[0] for a in m); pr=np.array([[a[0]-X0,np.interp(a[1],f._s,f._f)] for a in m]); rt=pr[np.argmin(pr[:,0]),1]-1-o['up']; b=o['ball']*g; w=o['wing']*g; W=H['wing'][0]*o['w']; nb=np.interp(H['mid']['base'][-1][1],f._s,f._f); dn=H['mid']['base'][-1][0]-X0; wr=H['wing'][1]-1+o['wr']*g
    up=pr[pr[:,1]<rt-6*g]; rad=np.interp(up[:,1],[up[0,1],rt-10*g],[o['br'][0]*g,o['br'][1]*g])
    def d(p):
        s=ell(p,(0,rt-1*g,b*.98),(b*1.02,b*.92,b)); q=p.copy()
        s=smin(s,ell(p,(b*.36,rt,b*.92),(b*.74,b*.80,b*.86)),3*g)
        t=np.full(len(p),1e3); pts=np.c_[np.zeros(len(up)),up[:,1],up[:,0]+rad]; pts=np.r_[pts,[[0,rt-3*g,b]]]; rr=np.r_[rad,b*.8]
        for i in range(len(pts)-1): t=np.minimum(t,cap(p,pts[i],pts[i+1],rr[i],rr[i+1]))
        s=smin(s,t,5*g); s=smin(s,cap(p,(0,rt+b*.55,b*.95),(0,nb-2*g,dn+4*g),4.6*g,4.8*g),2.5*g)
        al=ell(p,(W-w*.98,wr,max(26*g,dn+9*g)),(w*.98,w*1.02,w*1.45)); s=smin(s,al,2.2*g); no=ell(p,(W*.46,nb-3.2*g,dn+1*g),(5.6*g,4.2*g,9*g)); return np.where(-no>s,-no,s) 
    return d,(rt,nb,W,g,X0,wr)
def sculpt(P,n,show=True):
    f=F.Face(n); H=f.h; o=WHO[n]; q,A=L.pose(P,ref.turns(P)); q=q[:S]; q0=q.copy(); px=lambda q:np.c_[abs(q[:,0])*f.k,H['eye']-(q[:,2]-f.z0)*f.k]
    ins=np.zeros(S,bool)
    for r,i in inner.SETS: ins|=i
    ok=(~h.EARS)&(~ins)
    # length of the lower face, about the eyes
    a=px(q)[:,1]; lo=np.clip((a-H['eye']-18)/(H['k']*.104-18),0,1.25)*np.clip((f.y(H['root']+30)-q[:,1])/.05,0,1); q[:,2]-=(o['len']-1)*.104*lo
    f.z=lambda Y,_z=f.z: _z(Y)-(o['len']-1)*.104*np.clip((np.asarray(Y,float)-H['eye']-18)/(H['k']*.104-18),0,1.25)
    row=lambda q:np.interp(-q[:,2],-f.z(np.arange(H['eye']-120,H['eye']+200.)),np.arange(H['eye']-120,H['eye']+200.))
    # width: cheekbone to chin
    T=H['outline']; wd=[(w*np.interp(i,[0,2,3.2,6],[1.0,(1+o['jaw'])/2,o['jaw'],o['cw']])/(1+.045*np.clip((r-H['eye']-55)/20,0,1)),r) for i,(w,r) in enumerate(T)]; sl=lambda r:np.sort(abs(q[ok&(q[:,1]<f.y(H['root']-6))&(abs(row(q)-r)<4),0]))[-3:].mean()*f.k; a0=sl(wd[0][1])*1.0; wd[0]=(a0/1.0,wd[0][1]); wd[1]=((wd[1][0]+sl(wd[1][1]))/2,wd[1][1]); H2=dict(H,outline=wd); f.h=H2; q=FF.outline(q,f); f.h=H
    # planes
    nn=L.H.smooth(Q.normals(q),2); nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-9; fa,fb,ra,rb=carryrow(n); hk=fb['zyg'][0]/fa['zyg'][0]; b=np.c_[abs(q[:,0])*f.k/hk,np.interp(row(q),rb,ra)]; m=np.zeros(S); w=ok*np.clip((-Q.normals(q)[:,1]+.35)/.3,0,1)*(q[:,1]<f.y(H['root']-8))
    for k,TT in STROKE.items():
        for t,r,mm in TT: m+=np.exp(-(folds.seg(b,t)/r)**2)*mm*o[k]*.001
    m=L.H.smooth((m*w)[:,None],2)[:,0]; eye=np.linalg.norm((b-[38,182])*[1,1.7],axis=1); m*=np.clip((eye-22)/8,0,1); mc=np.linalg.norm(b-[33.5,257],axis=1); m*=np.where(b[:,1]>281,1,np.clip((mc-7)/9,0,1)); q+=nn*m[:,None]
    # mouth: narrower, the upper lip turned out and higher, both fuller
    ln=H['low'][0][1]; cw=H['low'][-1][0]; g=f.k/1240.; a=np.c_[abs(q[:,0])*f.k,row(q)]; fr=ok&(q[:,1]<f.y(H['root']-70)); z=np.exp(-((a[:,1]-ln)/(16*g))**2)*np.clip((cw*1.45-a[:,0])/(cw*.45),0,1)*fr; q[:,0]*=1+(o['mw']-1)*z
    arch=np.clip(1-(a[:,0]/(cw*1.02))**2,0,1); up=np.exp(-((a[:,1]-(ln-9*g))/(5*g))**2)*(a[:,1]<ln-.5)*np.clip((ln-a[:,1])/(4*g),0,1); q[:,2]+=.0024*up*arch*fr*(.6+.4*o['up']); d=RA.LIPS|(up>.05)
    dent=1-.22*np.exp(-(a[:,0]/(5.0*g))**2); q+=fr[:,None]*(arch*(.0024*o['up']*np.exp(-((a[:,1]-(ln-5*g))/(4.4*g))**2)*dent+.0012*o['lo']*np.exp(-((a[:,1]-(ln+7*g))/(5*g))**2)))[:,None]*np.array([0,-1,0])
    ph=np.exp(-((a[:,1]-(ln-17*g))/(6*g))**2-(a[:,0]/(13*g))**2)*fr*.75
    for _ in range(3): q+=ph[:,None]*(L.H.smooth(q,2)-q)
    # nose
    d,(rt,nb,W,gg,X0,wr)=noseform(n,f); hole=nose.HOLE; keep=q.copy(); y0=f.y(X0)
    for it in range(4):
        rr=row(q); p=np.c_[abs(q[:,0])*f.k,rr,(q[:,1]-y0)*f.k]; reg=ok&(~hole)&(p[:,0]<W+12*gg)&(rr>H['eye']-8)&(rr<nb+1.5*gg)&(p[:,2]<62*gg); i=np.nonzero(reg)[0]; x=p[i]; e=.25; v=d(x); G=np.stack([(d(x+e*u)-d(x-e*u))/(2*e) for u in np.eye(3)],1); G/=np.maximum(np.linalg.norm(G,axis=1,keepdims=True),1e-6)
        w=np.where(v<0,1.,np.exp(-(v/(4.5*gg))**2))*np.clip((rr[i]-H['eye']+8)/(14*gg),0,1); mv=-G*(np.clip(v,-9*gg,9*gg)*w*.7)[:,None]; D=np.zeros((S,3)); D[i]=np.c_[mv[:,0]*np.sign(q[i,0]),mv[:,2],-mv[:,1]]/f.k; D[abs(q0[:,0])<1e-6,0]=0
        q+=D
        if it<3: ww=np.zeros(S); ww[i]=.35*np.clip(w,0,1); q+=ww[:,None]*(L.H.smooth(q,1)-q)
    # what is inside goes with the rim
    o_=np.nonzero(ok&~hole&(np.linalg.norm(keep-keep[FF.IDS['tip']],axis=1)<.06))[0]; ih=np.nonzero(hole)[0]; dd,j=KT(keep[o_]).query(keep[ih],k=8); w=1/np.maximum(dd,1e-3)**2; w/=w.sum(1,keepdims=True); q[ih]+=((q-keep)[o_][j]*w[...,None]).sum(1); q=nose.holes(q,.003)
    q=Q.sym(q-q0)+q0; P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],q-q0)
    P=soft.shut(soft.shut(P)); print(n,'moved most mm',round(np.linalg.norm(q-q0,axis=1).max()*1e3,1)); return P
if __name__=='__main__':
    for n in sys.argv[1:]:
        P=sculpt(np.load(f'old/face_{n}.npy'),n); P=groove.nose(P,'f',rounds=8,most=35); np.save(f'face_{n}.npy',P); f=F.Face(n); q2,_=L.pose(P,ref.turns(P)); L.clay(FF.jobs(q2,f,n)); FF.sheet(f,n,f'c_{n}.png')
