"""one whole draconid, standing as on the sheet, in its underwear; for pictures"""
import sys,os; os.environ['KIN']='lizard'
import pickle,numpy as np,time
import paws4,parts,hide,rend
from fit1 import *
from hide import Hide,paint,COL,lin,noise,unit
from mouth import teeth
from parts import part,frames,line,grid,Skin,spine
def bone_mats(Bd): return {b:(Bd.M[b][0]@Bd.M[b][3]*Bd.M[b][1],Bd.M[b][2]-Bd.M[b][1]*Bd.M[b][0]@Bd.M[b][3]@Bd.B[b]) for b in MAIN}
def poseW(Bd,p,W):
    M=bone_mats(Bd); A=np.array([M[b][0] for b in MAIN]); o=np.array([M[b][1] for b in MAIN]); out=np.empty_like(p)
    for i in range(0,len(p),200000): w=W[i:i+200000]; a=np.einsum('vb,bij->vij',w,A); out[i:i+200000]=np.einsum('vij,vj->vi',a,p[i:i+200000])+w@o
    return out
def curl(Bd,T,deg=5):
    for s,g in(('_l',1),('_r',-1)):
        h=T['hand'+s]
        for f in('index','middle','ring','pinky'):
            ax_=Bd.B['pinky_01'+s]-Bd.B['index_01'+s]; r=h
            for i in(1,2,3): r=r@ax(ax_,g*CUR*deg*(1+.4*i)*(1.25 if f in('ring','pinky') else 1)); T[f'{f}_0{i}{s}']=r
    return T
CUR=1
def nape(Bd,Pb,G,cc):
    "no step where the head runs into the back of the neck"
    V=Bd.p*100; n=vnorm(Pb,Bd.T); w=Bd.ix('neck','head','spine_03'); z=V[:,2]; zn=Bd.B['neck_01'][2]*100; y=V[:,1]-Bd.B['neck_01'][1]*100
    m=ss(zn-6,zn+1,z)*ss(zn+15,zn+9,z)*ss(-3,1,y)*(w>.9); x=Pb.copy()
    for _ in range(140): x=x+(m*.5)[:,None]*(Bd.Wd@x-x)
    for sd in '_l','_r':      # and none where a stout forearm meets the wrist
        J=Bd.B['hand'+sd]; u=unit(J-Bd.B['lowerarm'+sd]); d=np.linalg.norm(Bd.p-J,axis=1)*100; m=ss(19,9,d)*(Bd.ix('lowerarm','hand')>.5)
        for _ in range(160): x=x+(m*.5)[:,None]*(Bd.Wd@x-x)
        v=x-J; al=(v@u)*100; r=v-(v@u)[:,None]*u; k=(.62 if Bd.sex=='m' else .32)*np.exp(-((al+1.5)/6.5)**2)*m; x=x+r*k[:,None]
        J=Bd.B['foot'+sd]; d=np.linalg.norm(Bd.p-J,axis=1)*100; m=ss(13,7,d)*ss(-3,0,(Bd.p[:,2]-J[2])*100)
        for _ in range(70): x=x+(m*.5)[:,None]*(Bd.Wd@x-x)
        J=Bd.B['upperarm'+sd]; u=unit(Bd.B['lowerarm'+sd]-J); c=J+u*.045+np.array([0,0,.03]); d=np.linalg.norm(x-c,axis=1)*100; n=vnorm(x,Bd.T); x=x+(n*.5+np.array([np.sign(J[0]),0,.25])*.5)*(np.exp(-(d/8.5)**2)*(.034 if Bd.sex=='m' else .046))[:,None]
    return x
def keepform(Bd,Pb,even=True):
    "where the shared body is finely made, a build must not fold it: along the middle of the hips the points move and grow as one piece with what lies round them"
    V=Bd.p*100; O=Pb*100-V; z=Bd.B['thigh_l'][2]*100; pw=Bd.W[:,MAIN.index('pelvis')]; near=(np.abs(V[:,0])<14)&(V[:,2]<z+9)&(V[:,2]>z-26)&(V[:,1]<12); m=near&(np.abs(V[:,0])<6.5)&(V[:,2]<z+1)&(pw>.3)
    for _ in range(3): m=m|(near&(Bd.Wd@m.astype(float)>.5))      # whole, without holes
    w=m.astype(float)
    for _ in range(14): w=np.maximum(m,w*.5+.5*(Bd.Wd@w)) if _<5 else w*.5+.5*(Bd.Wd@w)
    w=np.maximum(ss(0,.9,w),m*1.); ring=near&~m&(np.linalg.norm(V-V[m].mean(0),axis=1)<15); A=np.c_[V[ring],np.ones(ring.sum())]; X,*_=np.linalg.lstsq(np.vstack([A,A*[-1,1,1,1]]),np.vstack([O[ring],O[ring]*[-1,1,1]]),rcond=None); u_,s_,v_=np.linalg.svd(X[:3].T+np.eye(3)); M_=u_*np.clip(s_,.8,1.35)@v_; c_=V[m].mean(0); X=np.vstack([(M_-np.eye(3)).T,(X[3]+c_@X[:3]-c_@(M_-np.eye(3)).T)[None]])
    F=np.c_[V,np.ones(len(V))]@X; 
    sc=X[:3].T+np.eye(3); print('hips grow by',np.linalg.svd(sc)[1].round(2)); Q=V+O*(1-w)[:,None]+F*w[:,None]; T=Bd.T; ar=lambda p:np.linalg.norm(np.cross(p[T[:,1]]-p[T[:,0]],p[T[:,2]]-p[T[:,0]]),axis=1); tr=Bd.ix('spine')>.6
    for _ in range(6):      # and no fine face on the trunk is pulled to many times its size: the move is evened out round it
        bad=(ar(Q)>3*ar(V))&tr[T].all(1)
        if not bad.any() or not even: break
        h=np.zeros(len(V)); h[T[bad]]=1; h=np.clip(Bd.smooth(h,6)*4,0,1)[:,None]; d=Q-V; Q=V+d*(1-h)+Bd.smooth(d,25)*h
    return Q/100
def shape(sex,bust=0.):
    "the whole body before it is posed: cm, with feet, hands, head and neck; G is the head's record, K the sizes its bones are drawn at"
    Bd=Body(sex); K=pickle.load(open(f'w/W_{sex}.pkl','rb')); G,Pb=K['G'],K['P'].copy(); V=Bd.p*100; D=Bd.D; W=D['body_w']; B={b:p*100 for b,p in Bd.B.items()}; cc=G['V'][0]-V[0]      # head space = V + cc
    if bust: Pb=Pb+bust*Bd.key('BreastsLarge')
    fy,t1=paws4.feet(V,Bd.A,B,W,Bd.g,sex); hy,t2=paws4.hands(V,W,Bd.g,B,sex); off0=Pb*100-V; hk_=(KT(fy),KT(hy)); Pb=Pb+(fy-V+hy-V)/100; Pb=nape(Bd,Pb,G,cc); Pb=keepform(Bd,Pb); Pb=__import__('muscle').muscles(Bd,Pb,sex); Pb=keepform(Bd,Pb,False); Pb=__import__('browform').brow(Bd,Pb,G,cc,sex); P=Pb*100; N=vnorm(P,Bd.T); tips=[(e+off0[hk_[nm[:3]!='toe'].query(e,k=6)[1]].mean(0),d,up,nm,sd,R,Lc) for e,d,up,nm,sd,R,Lc in t1+t2]; return Bd,K,G,Pb,P,N,cc,tips,fy-V,hy-V
def claws_of(tips):
    out=[]
    for e,d,up,nm,sd,R,Lc in tips: p_,f_,al=paws4.claw(e,d,up,R*(1.22 if nm[:3]=='toe' else 1.3),Lc*(1.25 if nm[:3]=='toe' else 1.5),1.35 if nm[:3]=='toe' else .85); out.append(part(p_,np.r_[f_[:,[0,1,2]],f_[:,[0,2,3]]],'claw',al,np.tile(np.linspace(0,1,12,endpoint=False),len(al)//12),bone=('ball_' if nm[:3]=='toe' else nm+'_03_')+sd)); out.append(cuff(e,d,up,R*(1.12 if nm[:3]=='toe' else 1.25),out[-1]['bone']))
    return out
def cuff(e,d,up,R,bone,n=22,m=44):
    "the fold of skin a claw grows out of: thicker on top, two wrinkles"
    d=unit(np.array(d,float)); u=unit(up-(up@d)*d); sd=np.cross(d,u); t=np.linspace(0,1,n); a=np.linspace(0,2*np.pi,m,endpoint=False); pr=np.sqrt(np.clip(1-(2*t-1)**2,0,1)); tp=.5+.5*np.sin(a); r=R*(1.02+(.17*pr+.04*np.sin(t*19))[:,None]*(.55+.6*tp[None])); x=(-1.0+1.25*t)[:,None]*R*(.8+.35*tp[None]); P=np.array(e)+x[...,None]*d+r[...,None]*(np.cos(a)[None,:,None]*sd*.95+np.sin(a)[None,:,None]*u); al=np.repeat(t,m); return part(P.reshape(-1,3),grid(n,m),'ridge',.5+.0*al,np.repeat((2*t-1)*.75,m),f=np.repeat(.5+.5*np.sin(t*19),m),bone=bone)
def back_spikes(Bd,V,P,N,B,sex):
    "the row down the back: spikes and the body point each stands on"
    out=[]; vb=np.where((np.abs(V[:,0])<4)&(N[:,1]>.2)&(Bd.ix('spine','neck','pelvis')>.5))[0]; kz=KT(P[vb][:,[0,2]]); z=B['neck_01'][2]+ (9 if sex=='m' else 7); zt=B['tail_01'][2]+4
    while z>zt: d,j=kz.query([0,z],k=4); b=P[vb[j]].mean(0)*[0,1,1]; n=unit(N[vb[j]].mean(0)*[0,1,1]); u=(z-zt)/(B['neck_01'][2]+9-zt); h=(2.3+3.4*u**1.3)*(1. if sex=='m' else .62); p=spine(b,n+[0,0,.3],(0,.25,-1.),h,.62*h**.8,flat=.5); p['on']=vb[j[0]]; out.append(p); z-=h*1.55
    return out
def make(sex,col=None,levels=3,bust=None,clip=None):
    t0=time.time(); Bd,K,G,Pb,P,N,cc,tips,_,_=shape(sex,0. if bust is None else bust); D=Bd.D; V=Bd.p*100; B={b:p*100 for b,p in Bd.B.items()}; H=Hide(sex,G,P,N,Bd.T,D); C=COL[col or('red' if sex=='m' else 'blue')]
    T=curl(Bd,turns(Bd,STAND[sex])) if clip is None else __import__('clips').turns_of(Bd,*clip); q,Am=Bd.pose(Pb,T,K['S'],long=LONG[sex]); z0=q[:,2].min()
    X,NX,tr,ti,bb=rend.refine(P,N,Bd.T,levels=levels); print('points',len(X),round(time.time()-t0)); f=H.field(X,NX,ti,bb); ck,ro=paint(f,C); w=cover(Bd,sex,X,NX,f); Xd=X+NX*(f['h']*(1-w)-.25*w)[:,None]; Wx=(Bd.W[Bd.T[ti]]*bb[...,None]).sum(1); Q=poseW(Bd,Xd/100,Wx); L=[(Q,tr[~(w[tr]>.99).all(1)],ck,ro)]; print('skin',round(time.time()-t0))
    if clip is None:      # standing: the wraps
        pq=q[ARMS(Bd)<.3]; hz=Bd.M['thigh_l'][2][2]; L[0]=(poseW(Bd,(X+NX*f['h'][:,None])/100,Wx),tr,ck,ro); L.append(wrapcloth(pq,hz,.045 if sex=='m' else .055,.23 if sex=='m' else .19))
        if sex=='f': cz=q[Bd.grp('breast')>.5]; cz=cz[cz[:,1]<cz[:,1].min()+.03,2].mean(); L.append(wrapcloth(pq,hz,.075,.085,nz=50,chest=cz))
    else: L+=cloth(Bd,sex,P,N,X,ti,bb,tr,Wx,NX)
    Mh=bone_mats(Bd); rig=lambda p,b:p/100@Mh[b][0].T+Mh[b][1]; hs=lambda p:p-cc      # head space to body
    NG=vnorm(G['Y'],G['T']); prt=[]
    for p in parts.horns(sex,G['lift'])+parts.crest(sex,G,NG)+parts.ears(sex,G,NG): p['q']=rig(hs(p['p']),'head'); prt.append(p)
    for p in eyes(G): p['q']=rig(hs(p['p']),'head'); prt.append(p)
    for p in teeth(G,sex,lift=G['lift']): p['q']=rig(hs(p['p']),'head'); prt.append(p)
    for p in claws_of(tips): p['q']=rig(p['p'],p['bone']); prt.append(p)
    for p in back_spikes(Bd,V,P,N,B,sex): i=p['on']; p['q']=p['p']/100@Am[i].T+(q[i]-Am[i]@Pb[i]); prt.append(p)
    if clip is not None: cl,rr=hang(sex,Mh['pelvis'],B['tail_01']/100*[0,1,1],z0,q[np.isin(Bd.W.argmax(1),[MAIN.index(b+s) for b in('calf','foot','ball') for s in('_l','_r')])]); prt+=tailparts(sex,cl*100,rr,C)
    else:
     S=View(sex,'side',q[(q[:,2]<z0+.06),1].max(),z0); tp=np.array(parts.TAIL[sex]['px'],float); yz=np.c_[np.zeros(len(tp)),(tp[:,0]-S.c)/S.S+S.y0,(S.fl-tp[:,1])/S.S+z0]; root=(B['tail_01']/100*[0,1,1]); root=root@Mh['pelvis'][0].T+Mh['pelvis'][1]; yz+=(root+[0,.05,-.01]-yz[0])*np.linspace(1,0,len(tp))[:,None]**1.5
     yz[:,2]=np.maximum(yz[:,2],z0+np.array(parts.TAIL[sex]['r'])/100*1.0+.004); cl=line(np.vstack([yz[0]+[0,-.13,-.02],yz]),420); rr=np.interp(np.linspace(0,1,420),np.r_[0,(np.arange(len(tp))+1)/len(tp)],np.r_[parts.TAIL[sex]['r'][0]*.5,parts.TAIL[sex]['r']]); prt+=tailparts(sex,cl*100,rr,C)
    for p in prt: L.append(dress(p,C,sex))
    n=0; PP=[];TT=[];CC=[];RR=[]
    for a,b,c,r in L: PP.append(a);TT.append(b+n);CC.append(c);RR.append(r);n+=len(a)
    print('all',round(time.time()-t0),n); return dict(P=np.vstack(PP),T=np.vstack(TT),col=np.vstack(CC),rough=np.concatenate(RR),z0=z0,q=q,Bd=Bd,G=G,head=rig(hs(G['lift']+np.array([0,1.,-1.]))[None],'head')[0])
def hang(sex,M,root,floor,legs=None):
    "a heavy tail in any pose: it leaves the hips their own way, sinks under its weight and lies along the floor"
    px=np.array(parts.TAIL[sex]['px'],float)/SH[sex]['S']; ln=np.linalg.norm(np.diff(px,axis=0),axis=1).sum(); nt=len(parts.TAIL[sex]['r']); R=np.interp(np.linspace(0,1,120),(np.arange(nt)+1)/nt,parts.TAIL[sex]['r'])/100; p=root@M[0].T+M[1]; d=unit(M[0]@np.array([0,.80,-.45])); P=[p-d*.12,p]; ds=ln/119
    for i in range(1,120):
        lo=floor+R[i]*1.04+.004; gap=p[2]-lo; w=.055*np.clip(gap/.15,-1.5,1.)+.0; t=unit(np.array([d[0],d[1],0.])+1e-9); tgt=np.array([0,0,-1.]) if gap>.15 else unit(t+np.array([0,0,-gap*4.])); d=unit(d+(tgt-d)*(.05 if gap>.15 else .22)); 
        if i>95: d=unit(d+np.array([0,0,.09]))      # the tip lifts
        p=p+d*ds; p[2]=max(p[2],lo); P.append(p)
    P=np.array(P)
    if legs is not None:      # it lies round the legs, never through them: pushed out along the floor, the push spread along the tail
        from scipy.spatial import cKDTree
        t_=cKDTree(legs); Rr=np.r_[R,R[-1]][:len(P)]; ramp=ss(8,34,np.arange(len(P),dtype=float))[:,None]; side=None
        for _ in range(60):
            d_,j=t_.query(P); g=np.clip(Rr*1.03+.012-d_,0,None)*(np.arange(len(P))>8); 
            if g.max()<.004: break
            v=(P-legs[j])*[1,1,0.]; v=unit(v+1e-9); w_=int(g.argmax()); side=np.sign(v[w_,0]) or 1. if side is None else side; v=unit(v*[1,1,0]+np.array([side*.5,0,0])); push=v[w_]*g[w_]*np.exp(-((np.arange(len(P))-w_)/16.)**2)[:,None]; after=np.arange(len(P))>w_; push[after]=v[w_]*g[w_]*np.exp(-((np.arange(len(P))[after]-w_)/60.)**2)[:,None]; P=P+push*ramp
    return line(P[[0,1]+list(range(6,121,6))],420),np.interp(np.linspace(0,1,420),np.r_[0,(np.arange(nt)+1)/nt],np.r_[parts.TAIL[sex]['r'][0]*.5,parts.TAIL[sex]['r']])
def tailparts(sex,C,R,C_,k=3,M=240):
    p,T,U,S=parts.tail(sex,C,R); n=len(C); m=72; L=np.r_[0,np.cumsum(np.linalg.norm(np.diff(C,axis=0),axis=1))]; out=[]; tip=.945
    C2=line(C[::6],int(n*k)); s=np.linspace(0,1,int(n*k)); R2=np.interp(s,np.linspace(0,1,n),R); keep=s<=tip; p2,T2,U2,S2=parts.tail(sex,C2[keep],R2[keep],m:=260) if 0 else parts.tail(sex,C2[keep],R2[keep]); mm=72
    # finer round
    P=p2['p'].reshape(-1,mm,3); a=np.linspace(0,1,M+1)[:-1]*mm; i0=np.floor(a).astype(int); fr=(a-i0)[None,:,None]; P=P[:,i0%mm]*(1-fr)+P[:,(i0+1)%mm]*fr; ns=P.shape[0]; th=np.arange(M)/M*2*np.pi; up=np.cos(th)[None]; ss_=s[keep][:,None]; Ls=np.r_[0,np.cumsum(np.linalg.norm(np.diff(C2[keep],axis=0),axis=1))][:,None]; rad=R2[keep][:,None]; Pf=P.reshape(-1,3); tri_=grid(ns,M); Nf=vnorm(Pf,tri_)
    # scales in even rows like tiles; plates across the underside
    sz=np.maximum(rad*.30,.45); cum=np.r_[0,np.cumsum(np.diff(Ls[:,0])/sz[1:,0]/1.25)][:,None]; row=np.floor(cum); best=np.full((ns,M),-1e9); h=np.zeros((ns,M)); num=np.zeros((ns,M)); ya=np.zeros((ns,M)); xa=np.zeros((ns,M)); e_=np.zeros((ns,M)); circ=20.
    for dr in(0,-1):
        r_=row+dr; off=np.mod(r_,2)*.5; u=(np.broadcast_to(th[None],(ns,M))/(2*np.pi)*circ+off); ci=np.floor(u); x=(u-ci-.5)*2; y=cum-r_; rr=np.hypot(x*.98,np.maximum(y-.55,0)*1.9); ins=(rr<1)&(y<1.5)&(y>-.01); hh=.25+.62*y-.25*x*x; take=ins&(best<-dr*0-dr if 0 else ~(best>-1e8)); take=ins&((dr==-1)|(best<-1e8)); best=np.where(take,1,best); h=np.where(take,hh,h); ya=np.where(take,y,ya); xa=np.where(take,x,xa); e_=np.where(take,1-rr,e_); num=np.where(take,np.mod(np.sin(r_*12.9898+np.mod(ci,circ)*78.233)*43758.5453,1),num)
    nz_=lambda s_,k_:noise(Pf,s_,k_).reshape(ns,M)-.5; rim_=ss(0,.10,e_); rs2=np.mod(num*37.7,1); hgt=sz*(.25*h+.10*np.sqrt(np.clip(1-.8*xa**2,0,1)))*rim_*(1+.35*(rs2-.5))+rim_*(.05*nz_(.24,6)+.04*nz_(.1,5)); gap=1-ss(.0,.09,e_); belly=ss(.02 if sex=='m' else .12,-.10 if sex=='m' else -.22,up+.10*(noise(Pf,5,3).reshape(ns,M)-.5)); pit=np.maximum(rad*.62,1.); cu=np.r_[0,np.cumsum(np.diff(Ls[:,0])/pit[1:,0])][:,None]-.18*(1+up)**1; fr=cu-np.floor(cu); amp=1. if sex=='m' else .38; hb=rad*.062*amp*(.2+.8*fr**.9)*ss(1,.95,fr)*ss(0,.05,fr)+.07*nz_(.5,8)+.05*nz_(.13,28)+.05*nz_(1.1,26); gb=(ss(.90,.98,fr)*.9+ss(.06,0,fr)*.6)*(1. if sex=='m' else .45); hgt=hgt*(1-belly)+hb*belly; gap=gap*(1-belly)+gb*belly; fz=lambda q:np.broadcast_to(q,(ns,M)).reshape(-1)
    f=dict(h=fz(hgt),gap=fz(gap),pale=fz(belly),tone=(1+.50*(fz(num)-.5)*(1-fz(belly)))*(.86+.28*noise(Pf,6,9))*(1+.30*fz(nz_(1.5,80)))*(1+.24*fz(nz_(.24,6))),tint=fz(rs2*(1-belly)+.5*belly),shade=fz(.8*ss(.42,.0,ya)*(1-belly)+.7*ss(.5,.0,fr)*belly*amp),spk=fz(ss(.20,.36,nz_(.30,81))*rim_*(1-belly)),grain=fz(nz_(.24,6)+.6*nz_(.1,5)),high=fz(ss(.1,1.25,ya)*rim_*(1-belly)),num=fz(num),ins=np.zeros(ns*M),nos=np.zeros(ns*M),lid=np.zeros(ns*M),back=fz(ss(.2,.8,up)),n2=noise(Pf,11,40)); c,r=paint(f,C_); out.append(dict(kind='made',q=(Pf+Nf*f['h'][:,None])/100,t=tri_,c=c,r=r,f=f,Pf=Pf,Nf=Nf,ns=ns,s=s[keep]))
    # spikes down its back
    x=.055; Lt=Ls[-1,0]
    while x<.93:
        i=int(np.searchsorted(s[keep],x)); b=C2[i]+U2[i]*R2[i]*1.02; hg=(.62*R2[i]+1.7)*(1. if sex=='m' else .86)*ss(-.02,.10,x); q=spine(b,U2[i]*1.-T2[i]*.0,T2[i],hg,.50*hg**.88,flat=.34,curl=.3); q['q']=q['p']/100; out.append(q)
        for sg in(1,-1):
            if x<.72: v=unit(U2[i]*.72+S2[i]*sg*.70); q=spine(C2[i]+v*R2[i],v,T2[i],hg*.26,.30*hg**.8,flat=.5); q['q']=q['p']/100; out.append(q)
        x+=max(hg*.92/Lt,.012)
    i=np.where(s>=tip-.012)[0]; Q_=C2[i]; m_=28; T3,U3,S3=frames(Q_,U2[-1]); u=np.linspace(0,1,len(i)); r=R2[i]*1.10*(1-u)**.75*(1+.14*np.exp(-(u/.08)**2))+.02; a=np.linspace(0,2*np.pi,m_,endpoint=False); q=Q_[:,None]+r[:,None,None]*(np.cos(a)[None,:,None]*U3[:,None]+np.sin(a)[None,:,None]*S3[:,None]); q=part(q.reshape(-1,3),grid(len(i),m_),'horn',np.repeat(u,m_),np.tile(a/6.283,len(i)),f=np.repeat(np.mod(u*7,1),m_)); q['q']=q['p']/100; out.append(q); return out
def dress(p,C,sex):
    k=p['kind']
    if k=='made': return p['q'],p['t'],p['c'],p['r']
    q=p['q']; al,ac=p['al'],p['ac']; n=len(q); m=lambda a,b,t:np.asarray(a)*(1-np.asarray(t)[:,None])+np.asarray(b)*np.asarray(t)[:,None]; g=noise(q*100,.35,3); g2=noise(q*100,1.6,4)
    if k=='horn': f=p['f']; st=noise(np.c_[al*60,np.cos(ac*6.283)*14,np.sin(ac*6.283)*14],1.,15)-.5; fl=noise(np.c_[al*260,np.cos(ac*6.283)*5,np.sin(ac*6.283)*5],1.,16)-.5; c=m(C['horn'],C['hornd'],np.clip(.28+.75*ss(.25,.0,f)+.9*st+.5*fl+.55*ss(.75,1,al)+.35*(g2-.5)+.35*ss(.12,0,al),0,1))*(.82+.36*noise(np.c_[al*400,ac*60,ac*0],9,5))[:,None]; return q,p['t'],c,np.clip(.40+.4*st+.2*ss(.2,0,f),.2,.9)
    if k=='claw': c=m(C['claw'],C['hornd'],np.clip(.45*ss(.35,0,al)+.25*(g-.3),0,1)); return q,p['t'],c*(.85+.3*g2)[:,None],np.full(n,.30)
    if k in('spike',): c=m(C['spike'],C['base']*1.15,np.clip(.65*ss(.7,0,al)+.3*(g2-.5),0,1)); c=m(c,C['dark'],.55*ss(.75,1.,al)); return q,p['t'],c*(.8+.4*g)[:,None],np.full(n,.40)
    if k=='ridge':
        x=q*100; t_=np.clip(.5+.9*(p['f']-.5)+.7*(g2-.5),0,1); gp=np.maximum(ss(.05,0,np.minimum(al,1-al)),.8*ss(.72,1,np.abs(ac))); F_=dict(gap=gp,pale=np.zeros(n),tone=(.85+.3*g2)*(1+.3*(noise(x,.24,6)-.5)),high=ss(.8,.1,np.abs(ac))*.75,num=t_,tint=t_,shade=.5*ss(.25,0,al),spk=ss(.70,.86,noise(x,.30,81)),grain=noise(x,.12,5)-.5,ins=np.zeros(n),nos=np.zeros(n),lid=np.zeros(n),n2=g2); c,r=paint(F_,C); return q,p['t'],c,r
    if k=='rib': c=m(C['base']*.9,C['dark']*1.4,ss(.5,1,al)*.5); return q,p['t'],c*(.8+.4*g)[:,None],np.full(n,.42)
    if k in('web','fin'): v=np.abs(np.sin(al*9+ac*23+3*g2)); c=m(C['web'] if k=='web' else C['spike'],C['dark']*1.6,np.clip(.25*ss(.12,0,v)+.35*ss(.7,1,al)+.3*(g2-.4),0,1)); return q,p['t'],c*(.85+.3*g)[:,None],np.full(n,.45)
    if k=='tooth': return q,p['t'],m(lin((226,214,186)),lin((150,126,90)),ss(.4,0,al)),np.full(n,.28)
    return q,p['t'],p['c'],p['r']
def eyes(G):
    out=[]
    for sg,(b,R) in zip((1,-1),G['balls']):
        b=np.array(b)+G['lift']; a=np.radians(16)*sg; gz=np.array([np.sin(a),-np.cos(a),-.04]); gz/=np.linalg.norm(gz); n,m=90,120; th=np.linspace(0,np.pi,n); ph=np.linspace(0,2*np.pi,m,endpoint=False); up=unit(np.array([0,0,1.])-gz*gz[2]); sd=np.cross(gz,up); d=np.cos(th)[:,None,None]*gz+np.sin(th)[:,None,None]*(np.cos(ph)[None,:,None]*sd+np.sin(ph)[None,:,None]*up); p=(b+d*(R*1.0)).reshape(-1,3); d=d.reshape(-1,3); x,y=d@sd,d@up; fr=d@gz>0; r=np.hypot(x,y); ang=np.arctan2(y,x); iris=ss(.66,.60,r)*fr; slit=ss(.15,.07,np.abs(x)/np.sqrt(np.clip(1-(y/.52)**2,.01,1))*1.)*(np.abs(y)<.52)*fr; fib=.72+.45*noise(np.c_[np.cos(ang)*9,np.sin(ang)*9,r*3],.5,3); I=lin((242,178,22)); c=np.tile(lin((120,90,40)),(len(p),1)); c=c*(1-iris[:,None])+(I*(fib*(.75+.55*ss(.60,.2,r)))[:,None])*iris[:,None]; c*=(1-.75*np.exp(-((r-.63)/.05)**2)*fr)[:,None]; c=c*(1-slit[:,None])+.004*slit[:,None]; out.append(dict(kind='eye',p=p,t=grid(n,m),al=np.zeros(len(p)),ac=np.zeros(len(p)),c=c*1.15,r=np.full(len(p),.07)))
    return out
def garment(Bd,sex,X,NX):
    "how far inside the underwear each point is, cm (over 0 = covered)"
    z0=Bd.B['thigh_l'][2]*100; ax=np.abs(X[:,0]); z=X[:,2]-z0; fr=NX[:,1]<.15; hipx=17. if sex=='m' else 16.; t=np.clip(ax/hipx,0,1.4); top=np.where(fr,4.0+(5.5 if sex=='f' else 4.)*t**1.7,(6.5 if sex=='m' else 5.0)+3.*t); low=np.where(fr,-18.+21.5*ss(.16,1.,t)**.9 if sex=='f' else -23.+6.*ss(.5,1.1,t),-15.5+15.*ss(.25,1.05,t) if sex=='f' else -21.+4.*ss(.5,1.1,t)); return np.minimum(top-z,z-low)
def garment_top(Bd,X,NX):
    br=Bd.grp('breast'); c=(Bd.p[br>.5]*100); z=X[:,2]-c[:,2].mean(); ax=np.abs(X[:,0]); fr=NX[:,1]<.1; band=np.minimum(z+7.2,(3.4+2.2*ss(3,9,ax)-1.2*np.exp(-(ax/2.5)**2)-1.5*ss(12,16,ax))*ss(.75,.2,NX[:,1])-3.2*ss(.2,.75,NX[:,1])-z); sx=9.3; strap=np.minimum(.85-np.abs(ax-sx),z-1); return np.maximum(band,np.where(z<30,strap,-9))
def cover(Bd,sex,X,NX,f):
    wb=(Bd.ix('pelvis','thigh','spine')[Bd.T[0]] is None); e=garment(Bd,sex,X,NX); arm=np.abs(X[:,0])>24; e=np.where(arm,-9,e); w=ss(-.1,.35,e)
    if sex=='f': e2=np.where(np.abs(X[:,0])>19,-9,garment_top(Bd,X,NX)); e2=np.where(X[:,2]>Bd.B['neck_01'][2]*100+9,-9,e2); w=np.maximum(w,ss(-.1,.35,e2))
    return w
from scipy.spatial import ConvexHull
from scipy.ndimage import gaussian_filter1d as g1,maximum_filter1d as mx1
def ARMS(Bd): return Bd.W[:,[i for i,b in enumerate(MAIN) if b.startswith(('upperarm','lowerarm','hand','thumb','index','middle','ring','pinky'))]].sum(1)
def wrapcloth(p,hip,top,bot,na=360,nz=90,chest=None):
    "a wrap: hangs round everything at its height as one closed plain ring; p = posed points without arms, hip = height of the hip joints"
    z1=hip if chest is None else chest; zs=np.linspace(z1+top,z1-bot,nz); th=np.linspace(0,2*np.pi,na,endpoint=False); d=np.c_[np.cos(th),np.sin(th)]; yc=np.ptp(p[np.abs(p[:,2]-z1)<.02,1])/2+p[np.abs(p[:,2]-z1)<.02,1].min(); R_=[]
    for z in zs:
        s=p[np.abs(p[:,2]-z)<.008][:,:2]-[0,yc]; h=ConvexHull(s).equations; x=d@h[:,:2].T; R_.append(np.where(x>1e-6,-h[:,2]/np.maximum(x,1e-6),9).min(1))
    R_=np.array(R_); R_=np.maximum.accumulate(R_,0) if chest is None else R_; R_=g1(mx1(R_,5,axis=0),3,axis=0); R_=np.maximum(R_,np.array(R_)); s=np.linspace(0,1,nz)[:,None]; fold=(np.sin(th*17+1.3*np.sin(th*3))*.6+np.sin(th*29+2.)*.4)[None]
    R_=R_+.017+(.004*s+(.0045*ss(.12,1,s))*(fold+1) if chest is None else .0012*(fold+1)*np.sin(np.pi*s)); band=ss(.15,.11,s)*.005; R_=R_+band*np.ones_like(R_); P3=np.stack([R_*d[None,:,0],R_*d[None,:,1]+yc,np.repeat(zs[:,None],na,1)+.006*s*np.sin(th*5+.7)[None]],-1)
    inner=P3[::-1]-np.r_[d.T,np.zeros((1,na))].T[None]*.0035; Z=np.concatenate([P3,inner]); n=len(Z); V_=Z.reshape(-1,3); i,j=np.meshgrid(np.arange(n-1),np.arange(na),indexing='ij'); i,j=i.ravel(),j.ravel(); k=(j+1)%na; F_=np.r_[np.c_[i*na+j,(i+1)*na+j,(i+1)*na+k],np.c_[i*na+j,(i+1)*na+k,i*na+k]]; u=np.tile(th*100*.28*100/100,n); z_=V_[:,2]*100
    w_=noise(np.c_[V_*100*[1,1,6]],1.2,21)*.5+noise(np.c_[V_*100*[6,6,1]],1.2,22)*.5; s_=np.repeat(np.r_[s[:,0],s[::-1,0]],na); edge=np.maximum(ss(.965,.975,s_),((s_>.118)&(s_<.135))*1.); c=np.array(lin((74,50,34)))*(.55+.8*w_)[:,None]; c=c*(1-edge[:,None])+np.array(lin((150,118,62)))*(.6+.7*w_)[:,None]*edge[:,None]; return V_,F_,c,np.full(len(V_),.8)
def cloth(Bd,sex,P,N,X,ti,bb,tr,Wx,NX=None):
    "underwear: stretched cloth over the body, hemmed"
    from wrap import wrap; L=[]; B=Bd.B; z0=B['thigh_l'][2]*100; tree=KT(X); up=(Bd.ix('upperarm','lowerarm')[Bd.T[ti]]*bb).sum(1); k=up<.5
    J=[(lambda p,n:garment(Bd,sex,p,n),(-30,-28,z0-(24 if sex=='f' else 34)),(30,30,z0+15),5.,2.2)]
    if sex=='f': zb=(Bd.p[Bd.grp('breast')>.5]*100)[:,2].mean(); J.append((lambda p,n:garment_top(Bd,p,n),(-19,-26,zb-12),(19,24,zb+32),3.5,.9))
    for rule,lo,hi,cl,sg in J:
        m=k&(X>np.array(lo)-9).all(1)&(X<np.array(hi)+9).all(1); XX,NN=X[m],NX[m]
        ell=None
        if cl==5.:      # a plain panel in front: the cloth is laid over the smoothed shape, not over every dent
            zc=z0-7.; z_=(np.abs(P[:,0])<(9 if sex=='m' else 5))&(P[:,2]<zc+(7 if sex=='m' else 1))&(P[:,2]>zc-22)&(Bd.ix('pelvis','thigh','spine')>.5)&(P[:,1]<9); k_=Bd.smooth(z_.astype(float),4); y=P.copy()
            for _ in range(1500): y=y+(.9*k_)[:,None]*(Bd.Wd@y-y)
            XX,NN,_,_,_=rend.refine(y,vnorm(y,Bd.T),Bd.T,levels=2); m=(np.abs(XX[:,0])<36)&(XX>np.array(lo)-9).all(1)&(XX<np.array(hi)+9).all(1); XX,NN=np.repeat(XX[m],3,0),np.repeat(NN[m],3,0)
            if sex=='m': h=(np.abs(y[:,0])<4)&(np.abs(y[:,2]-zc)<3)&(y[:,1]<3); ell=([0,np.median(y[h,1])+2.2,zc-4.5],[6.6,6.0,12.5])
            else: h=(np.abs(P[:,0])<4)&(np.abs(P[:,2]-zc-3)<2)&(N[:,1]<-.4); ell=([0,np.median(P[h,1])+2.9,zc-1.],[7.5,3.2,8.5])
        Y,T,E=wrap(XX,NN,lo,hi,rule,cl,sg,ell=ell); n=vnorm(Y,T); d,j=tree.query(Y,k=6,workers=-1); w=1/(d+.5)**2; w/=w.sum(1,keepdims=True); W=(Wx[j]*w[...,None]).sum(1)
        hem=np.exp(-((E-.5)/.28)**2); stitch=np.exp(-((E-.95)/.08)**2); wr=noise(Y*[1,1,2.2],3.,12)-.5; th=-.35*ss(.25,0,E)+.10*hem-.05*stitch+.10*wr; q=poseW(Bd,(Y+n*th[:,None])/100,W); c=np.array(lin((30,30,33)))*(.75+.5*noise(Y,.10,14))[:,None]*(1-.35*stitch)[:,None]; L.append((q,T,c,np.full(len(Y),.62)))
    return L
if __name__=='__main__':
    from PIL import Image; sex=sys.argv[1]; F=make(sex,levels=int(sys.argv[2]) if len(sys.argv)>2 else 2); pickle.dump({k:v for k,v in F.items() if k not in('Bd','G')},open(f'w/F_{sex}.pkl','wb')); h=F['head']; z=F['z0']; g=lambda at,y,p,w,wh:rend.render(F['P'],F['T'],F['col'],F['rough'],at,y,p,w,wh,ao=12,sun=4,ground=z,bg=(.19,.19,.20))
    Image.fromarray(np.hstack([g((0,.15,z+.95),y,4,2.3,(560,620)) for y in(0,35,90,180)])).save(f'w/f_{sex}.jpg',quality=90); Image.fromarray(np.hstack([g(h,y,11,.62,(740,620)) for y in(0,35,90)])).save(f'w/fh_{sex}.jpg',quality=90)
