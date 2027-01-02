"""the draconids' feet and hands: a broad foot on four strong clawed toes (the pawn's fifth lies inside the fourth), stout clawed fingers. cm, on the pawn's own points"""
import os; os.environ['KIN']='lizard'
import numpy as np,scipy.sparse as sp
from lizard import fingers,FN,unit,ss
# the sheet's measures, in the pawn's own (unscaled) cm: width over the toes, how far the toes' tips reach before the ankle, toe thickness, claw
M=dict(m=dict(wide=20.,toe=(9.4,11.,10.4,8.6),r=2.7,claw=6.4,root=1.75,inst=2.6,fan=(-7,1,11,25)),f=dict(wide=17.,toe=(8.2,9.6,9.,7.4),r=2.2,claw=5.4,root=1.42,inst=2.0,fan=(-7,1,11,24)))
def split(V,A,ft,u,v):
    As=A[ft][:,ft]; best=None
    for sk in(.2,.3,.4,.5):
        for cut in np.arange(0,6,.25):
            m=u+sk*v>cut
            if not m.any(): continue
            n,l=sp.csgraph.connected_components(As[m][:,m],False); c=np.bincount(l); big=[i for i in range(n) if c[i]>25]
            if len(big)==5 and(best is None or m.sum()>best[0]): best=(m.sum(),m,l,big)
    _,m,l,big=best; idx=np.where(m)[0]; return sorted([idx[l==b] for b in big],key=lambda t:v[t].mean())
def feet(V,A,B,W,g,sex):
    Q=M[sex]; Y=V.copy(); tips=[]; Wd=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
    for sd,sg in(('l',1),('r',-1)):
        ix=[g.index('foot_'+sd),g.index('ball_'+sd)]; w=W[:,ix].sum(1); ft=np.where((w>.02)&(V[:,0]*sg>0))[0]; P=V[ft]; ball=B['ball_'+sd]; an=B['foot_'+sd]; d=unit((ball-an)*[1,1,0]); x=np.array([-d[1],d[0],0]); x=x if x[0]*sg>0 else -x; z0=V[ft,2].min(); u=(P-ball)@d; v=(P-ball)@x; h=P[:,2]-z0
        T=split(V,A,ft,u,v); al=(an-ball)@d; f=ss(al*.9,-.5,u); near=np.abs(u+2)<2; c0=(v[near].max()+v[near].min())/2; w0=np.ptp(v[near]); sc=Q['wide']/w0
        cx=.8*Q['wide']/20; nv=v*(1-f)+(c0+cx*f+(v-c0)*(1+(sc-1)*f))*f; nu=u.copy(); up=h*(1+ss(.5,3.5,h)*.22*ss(al*1.5,-3,u)*(1-.5*ss(-3,2,u)))+Q['inst']*ss(1.2,4.5,h)*np.exp(-((u-al*.35)/5.)**2)+(2.05*Q['r']-h[np.abs(u)<1.5].max())*1.05*ss(.6,2.8,h)*np.exp(-((u-.5)/3.6)**2); heel=ss(al-1,al-4.5,u); nv=np.where(heel>0,nv*(1+.16*heel),nv); nu=nu-heel*1.0-4.2*ss(-7,2.5,u)
        N=P+d*(nu-u)[:,None]+x*(nv-v)[:,None]+np.array([0,0,1.])*(up-h)[:,None]
        # toes: new axes side by side, fanned; each keeps its own rings
        R=Q['r']; xs=c0+cx+np.linspace(-.5,.5,4)*(Q['wide']-2*R*.95); base=-1.2
        for i,t in enumerate(T):
            k=min(i,3); s=(u[t]-u[t].min())/np.ptp(u[t]); a=np.radians(Q['fan'][k]); dd=d*np.cos(a)+x*np.sin(a); xx=-d*np.sin(a)+x*np.cos(a); base=u[t].min()-4.4; L=Q['toe'][k]-1.2-base
            bins=np.linspace(0,1,9); ctr=np.array([np.r_[(v[t][np.abs(s-b)<.14].max()+v[t][np.abs(s-b)<.14].min())/2,(h[t][np.abs(s-b)<.14].max()+h[t][np.abs(s-b)<.14].min())/2,np.ptp(v[t][np.abs(s-b)<.14])/2,np.ptp(h[t][np.abs(s-b)<.14])/2] for b in bins]); cv,ch,rv,rh=[np.interp(s,bins,ctr[:,j]) for j in range(4)]
            a1=(v[t]-cv)/np.maximum(rv,.3); a2=(h[t]-ch)/np.maximum(rh,.3); sh=.3 if i==4 else 1.
            r=R*(1.+.16*np.exp(-((s-.36)/.16)**2)-.10*np.exp(-((s-.62)/.12)**2)+.08*np.exp(-((s-.82)/.12)**2))*np.where(s>.88,np.sqrt(np.clip(1-((s-.88)/.14)**2,.15,1)),1); zc=r*.92+1.15*np.exp(-((s-.34)/.2)**2)*R/2.7; o=ball*[1,1,0]+[0,0,z0]
            p=o+d*base+x*(xs[k])+dd[None]*(s*L)[:,None]*(.6 if i==4 else 1.)+xx[None]*(a1*r*sh)[:,None]+np.array([0,0,1.])*(zc+a2*r*.92*sh)[:,None]; kk=ss(0.,.5,s)[:,None]; kk=kk if i<4 else np.maximum(kk,ss(-.05,.12,s)[:,None]); N[t]=N[t]*(1-kk)+p*kk
            if i<4: e=o+d*base+x*xs[k]+dd*(L-.35*R); e=e+np.array([0,0,R*1.12]); tips.append((e,unit(dd-np.array([0,0,.10])),np.array([0,0,1.]),'toe%d'%i,sd,Q['root'],Q['claw']))
        ww=ss(.05,.6,w[ft])[:,None]; D=np.zeros_like(V); D[ft]=(N-P)*ww
        m=np.zeros(len(V)); q=np.concatenate(T); m[ft]=ss(.05,.5,w[ft]); m[ft[q]]=0
        for _ in range(10): D=D+(m*.5)[:,None]*(Wd@D-D)      # web and instep run over into each other
        m=np.zeros(len(V)); m[ft[q]]=.45
        for _ in range(3): Z_=V+D; D=D+m[:,None]*(Wd@Z_-Z_)
        Y+=D; lo=ft[Y[ft,2]<z0]; Y[lo,2]=z0
    return Y,tips
def hands(V,W,g,B,sex):
    "the fingers stouter, squarer at the last joint, a claw on each"
    Y,tp=fingers(V,W,g,B); k0=1.22 if sex=='m' else 1.13; tips=[]
    for sd in 'lr':
        for f in FN:
            n=[f'{f}_0{i}_{sd}' for i in(1,2,3)]; w=W[:,[g.index(q) for q in n]].sum(1); i=np.where(w>.3)[0]; P0=Y[i]; J=[B[q] for q in n]; end=J[2]+unit(J[2]-J[1])*np.max((V[i]-J[2])@unit(J[2]-J[1])); J=np.array(J+[end]); best=np.full(len(i),1e9); ax=np.zeros((len(i),3)); s_=np.zeros(len(i))
            for a in range(3):
                e=J[a+1]-J[a]; t=np.clip((P0-J[a])@e/(e@e),-.3 if a==0 else 0,1.1 if a==2 else 1); q=J[a]+t[:,None]*e; dd=np.linalg.norm(P0-q,axis=1); b=dd<best; best[b]=dd[b]; ax[b]=q[b]; s_[b]=(a+np.clip(t,0,1)[b])/3
            r=P0-ax; kk=k0*(1+.10*np.exp(-((s_-.34)/.08)**2)+.08*np.exp(-((s_-.67)/.07)**2)); Y[i]=P0+r*((kk-1)*ss(.3,.8,w[i]))[:,None]
    for q in tp: tips.append((q[0],q[1],q[2],q[3],q[4],q[5]*(1.12 if sex=='m' else 1.05) if len(q)>5 else .8,3.6 if sex=='m' else 3.1))
    return Y,tips
def claw(p,d,up,R,L,bend=1.0,rings=12,m=12,flat=.86):
    "a curved claw, thick at the root, its root inside the skin. points, faces, along 0..1"
    side=unit(np.cross(d,up)); P=[]; s=np.linspace(0,1,rings); a=1.15*bend; C=np.array([p-d*R*.75+ (d*np.sin(a*t)+up*(np.cos(a*t)-1+.22*np.sin(np.pi*t)*.6))*L/a for t in s]); T=np.gradient(C,axis=0); T=unit(T)
    for c,tg,t in zip(C,T,s):
        u=unit(up-(up@tg)*tg); r=R*(1-t)**.72*(1+.10*np.exp(-((t-.12)/.08)**2))+.02; P+=[c+side*np.cos(b)*r*flat+u*np.sin(b)*r*(1.08 if np.sin(b)>0 else .86) for b in np.linspace(0,2*np.pi,m,endpoint=False)]
    return np.array(P),np.array([(i*m+j,i*m+(j+1)%m,(i+1)*m+(j+1)%m,(i+1)*m+j) for i in range(rings-1) for j in range(m)]),np.repeat(s,m)
if __name__=='__main__':
    import sys; sys.path.insert(0,'/home/user/drac'); os.chdir('/home/user/drac'); import lib,qclay; ims=[]
    for s in 'mf':
        Bd=lib.Body(s); V=Bd.p*100; W=Bd.D['body_w']; B={b:p*100 for b,p in Bd.B.items()}; Y,t1=feet(V,Bd.A,B,W,Bd.g,s); H,t2=hands(V,W,Bd.g,B,s); Z=V+(Y-V)+(H-V); C=[claw(*q[:3],q[5],q[6],1.15 if q[3][:3]=='toe' else .75) for q in t1+t2]; P=[Z];T=[Bd.T];c=[np.full((len(Z),3),.4)];n=len(Z)
        for p,f,_ in C: P.append(p);T.append(np.vstack([f[:,[0,1,2]],f[:,[0,2,3]]])+n);c.append(np.full((len(p),3),.06));n+=len(p)
        P,T,c=np.vstack(P),np.vstack(T),np.vstack(c); ft=(B['foot_l']+B['ball_l'])/2; hd=B['middle_01_l']; ims+=[qclay.shot(P,T,ft+[0,-3,1],y,p,34,500,col=c) for y,p in((15,12),(60,12),(15,70),(195,15))]+[qclay.shot(P,T,hd,y,p,26,500,col=c) for y,p in((0,10),(0,80))]
    qclay.sheet(ims,6,'w/paw.jpg')
