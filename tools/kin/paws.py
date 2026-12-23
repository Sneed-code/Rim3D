"""Paws out of the pawn's own hands and feet: thicker fingers with pads, short fat toes in an arc. Same points, so it is a morph."""
from kinfit import *
FN=('thumb','index','middle','ring','pinky')
def seg(P,a,b):
    d=b-a; L=np.linalg.norm(d); t=((P-a)@d)/L**2; return t,a+np.clip(t,0,1)[:,None]*d,d/L
def unit3(a): return a/np.linalg.norm(a)
def hands(V,W,g,B,Bt,thick=1.36,tip=1.20,short=.86):
    Y=V.copy(); pad=np.zeros(len(V)); tips=[]
    for sd in('l','r'):
        hb=B['hand_'+sd]; mid=B['middle_01_'+sd]; ix=B['index_01_'+sd]; pk=B['pinky_01_'+sd]
        fwd=mid-hb; across=pk-ix; pn=np.cross(fwd,across); pn/=np.linalg.norm(pn); 
        th=B['thumb_02_'+sd]-hb; 
        if pn[2]>0: pn=-pn                                     # palm looks down in the rest pose
        for f in FN:
            nm=[f'{f}_0{i}_{sd}' for i in(1,2,3)]; w=W[:,[g.index(n) for n in nm if n in g]].sum(1)
            pts=[B[n] for n in nm]; i=np.where(w>.5)[0]; d3=pts[2]-pts[1]; d3/=np.linalg.norm(d3); end=pts[2]+d3*((V[i]-pts[2])@d3).max(); pts.append(end)
            k=np.where(w>.02)[0]; best=np.full(len(k),1e9); C=np.zeros((len(k),3)); s=np.zeros(len(k))
            for j in range(3):
                t,c,d=seg(V[k],pts[j],pts[j+1]); r=np.linalg.norm(V[k]-c,axis=1); m=r<best; best[m]=r[m]; C[m]=c[m]; s[m]=j+np.clip(t[m],0,1)
            u=s/3; ww=ss(.05,.6,w[k])*ss(.0,.22,u+.0)
            bulge=1+(thick-1)*(1-.25*np.sin(np.pi*np.clip((s%1),0,1)))+(tip-1)*np.exp(-((s-2.55)/.35)**2)
            off=(V[k]-C)*bulge[:,None]; und=np.clip((off@pn)/np.maximum(np.linalg.norm(off,axis=1),1e-6),0,1)
            off+=pn*(und*.16*(np.exp(-((s-2.5)/.3)**2)+.6*np.exp(-((s-1.45)/.28)**2)))[:,None]
            C2=pts[0]+(C-pts[0])*(1-(1-short)*u[:,None]); Y[k]+=((C2+off)-V[k])*ww[:,None]
            pad[k]=np.maximum(pad[k],ss(.35,.7,und)*np.maximum(np.exp(-((s-2.5)/.36)**4),np.exp(-((s-1.45)/.3)**4)))
            # the fingertip: one round end over the pawn's nail, with a strong claw out of the top of it
            up=-pn
            if f=='thumb': up=unit3(unit3(end-B['index_02_'+sd])-.55*pn)
            up=unit3(up-(up@d3)*d3); e2=pts[0]+(end-pts[0])*short; a0=pts[2]+(e2-pts[2])*.42; q=Y[k]-a0; ax_=q@d3; ln3=(e2-a0)@d3; mine=(w[k]>.5)&(s>2.0)
            c_=(Y[k][mine&(np.abs(ax_)<.25)]-a0); c_=c_-np.outer(c_@d3,d3); mid_=(c_.max(0)+c_.min(0))/2; a0=a0+mid_; q=Y[k]-a0; ax_=q@d3; R=np.percentile(np.linalg.norm(c_-mid_,axis=1),60)
            r_=np.sqrt((ax_/ln3)**2+(np.linalg.norm(q-np.outer(ax_,d3),axis=1)/R)**2); m=ss(-.12*ln3,.35*ln3,ax_)*mine; Y[k]+=q*(1/np.maximum(r_,.25)-1)[:,None]*m[:,None]
            tips.append((a0+d3*ln3*.93,d3,up,f,sd,R))
        # the palm's own pad
        c=(ix+pk)/2*.55+hb*.45; q=V-c; h=np.linalg.norm(q-np.outer(q@pn,pn),axis=1); hw=W[:,[i for i,n in enumerate(g) if n.endswith('_'+sd) and n.split('_')[0] in FN+('hand',)]].sum(1)
        N=(q@pn); p=ss(3.0,2.0,h)*(N>.25)*(hw>.5); Y+=pn*(p*.25)[:,None]; pad=np.maximum(pad,p)
    return Y,pad,tips
def build(V,W,g,B,kin,w):
    '''the trunk and limbs of this kind of animal: a deep chest, high rolling shoulders, wrists and ankles as strong as the paws on them'''
    Y=V.copy(); k=.62 if w else 1.; cat=kin=='panther'; ix=lambda *n:W[:,[i for i,q in enumerate(g) if q.startswith(n)]].sum(1); z=V[:,2]
    for sd in('l','r'):
        for a,b,names,r0,r1,r2 in(('upperarm','lowerarm',('upperarm_'+sd,'upperarm_twist_01_'+sd,'arm_soft_'+sd),.05,.05,.06),('lowerarm','hand',('lowerarm_'+sd,'lowerarm_twist_01_'+sd,'lowerarm_twist_02_'+sd),.06,.13 if cat else .09,.30 if cat else .20),('calf','foot',('calf_'+sd,'calf_twist_01_'+sd,'calf_twist_02_'+sd),.0,.05,.24 if cat else .16)):
            i=np.where(ix(*names)>.02)[0]; t,c,d=seg(V[i],B[a+'_'+sd],B[b+'_'+sd]); u=np.clip(t,0,1); s=np.interp(u,[0,.15,.5,.85,1],[r0,r0,r1,(r1+r2)/2,r2])*k; Y[i]+=(V[i]-c)*(s*np.clip(ix(*names)[i],0,1))[:,None]
        i=np.where(ix('hand_'+sd)>.02)[0]; t,c,d=seg(V[i],B['hand_'+sd],B['middle_01_'+sd]); Y[i]+=(V[i]-c)*(np.interp(np.clip(t,0,1),[0,.5,1],[.30 if cat else .20,.20,.12])*k*ix('hand_'+sd)[i])[:,None]
    for sd,sg in(('l',1),('r',-1)):      # the ball of the shoulder, round on every side
        c=B['upperarm_'+sd]*.8+B['lowerarm_'+sd]*.2; q=V-c; r=np.linalg.norm(q,axis=1); Y+=q/np.maximum(r,1e-6)[:,None]*(.18*k*np.exp(-(r/11.)**2)*(V[:,0]*sg>0))[:,None]
    nk=B['neck_01']; up=B['upperarm_l']; ch=ss(nk[2]-34,nk[2]-16,z)*ss(nk[2]+1,nk[2]-8,z)*np.clip(ix('spine','clavicle'),0,1); soft=1-np.clip(ix('breast')*1.6,0,1) if w else 1.
    mid=nk[1]+1.; Y[:,1]+=(V[:,1]-mid)*ch*(.10 if cat else .15)*k*np.where(V[:,1]<mid,soft,1); Y[:,0]+=V[:,0]*ch*(.03 if cat else -.02)*k
    if not cat: Y[:,1]-=ch*soft*1.0*k*np.exp(-(V[:,0]/3.5)**2)*(V[:,1]<mid)                        # a wolf's keel
    ax=np.abs(V[:,0]); tr=np.exp(-((ax-up[0]*.48)/(up[0]*.34))**2-((z-(up[2]+3.5))/5.)**2)*ss(-6,3,V[:,1]-nk[1]+3); Y[:,2]+=2.3*k*tr; Y[:,1]+=1.1*k*tr      # shoulders rise into the neck
    return Y
def feet(V,A,B,W,g,wide=1.30,toe=1.06):
    Y=V.copy(); pad=np.zeros(len(V)); tips=[]
    for sd,sg in(('l',1),('r',-1)):
        ft=np.where((V[:,2]<12)&(V[:,0]*sg>0)&(W[:,[g.index('foot_'+sd),g.index('ball_'+sd)]].sum(1)>.05))[0]; P=V[ft]; ball=B['ball_'+sd]; an=B['foot_'+sd]
        d=(ball-an)*[1,1,0]; d/=np.linalg.norm(d); x_=np.array([-d[1],d[0],0])*1.0; x_=x_ if x_[0]*sg>0 else -x_    # x_: towards the little toe
        u=(P-ball)@d; v=(P-ball)@x_; z=P[:,2]
        best=None; Asub=A[ft][:,ft]
        for sk in(.2,.3,.4,.5):
            for cut in np.arange(0,6,.25):
                m=u+sk*v>cut; n,l=sp.csgraph.connected_components(Asub[m][:,m],False); c=np.bincount(l) if m.any() else []; big=[i for i in range(n) if c[i]>25]
                if len(big)==5 and (best is None or m.sum()>best[0]): best=(m.sum(),m,l,big)
        assert best,'toes not found'; _,m,l,big=best; idx=np.where(m)[0]; toes=[idx[l==b] for b in big]; toes.sort(key=lambda t:v[t].mean())
        # the foot itself broadens towards the toes
        w=ss(-9,0,u); v2=v*(1+(wide-1)*w)+.0; z2=z*(1+.10*w*(z>.6)); u2=u-1.1*ss(-2,4,u)
        cen=np.array([v[t].mean() for t in toes]); vmin,vmax=v2[u>-3].min(),v2[u>-3].max(); W5=(vmax-vmin+.5); rad=np.array([.98,1.12,1.12,1.06,.92])*W5/10.0; pos=np.cumsum(np.r_[0,(rad[:-1]+rad[1:])*.97]); pos=pos-pos.mean()+(vmin+vmax)/2+.05
        rc=np.array([np.mean([v2[t][(u[t]-u[t].min())<.35*(u[t].max()-u[t].min())].min(),v2[t][(u[t]-u[t].min())<.35*(u[t].max()-u[t].min())].max()]) for t in toes])
        edge=np.r_[vmin,(rc[:-1]+rc[1:])/2,vmax]; edge=.5*edge+.5*np.linspace(vmin,vmax,6); pos=(edge[:-1]+edge[1:])/2; rad=np.diff(edge)/2*1.10; rad=.6*rad+.4*rad.mean()
        base_u=u2.copy(); Q=np.stack([u2,v2,z2],1)
        for i,t in enumerate(toes):
            q=np.stack([u[t],v[t],z[t]],1); u0,u1=q[:,0].min(),q[:,0].max(); s=(q[:,0]-u0)/(u1-u0)
            cv=np.interp(s,np.linspace(0,1,6),[q[np.abs(s-k)<.18][:,1].mean() for k in np.linspace(0,1,6)]); cz=np.interp(s,np.linspace(0,1,6),[(q[np.abs(s-k)<.18][:,2].max()+q[np.abs(s-k)<.18][:,2].min())/2 for k in np.linspace(0,1,6)])
            o=np.stack([q[:,1]-cv,q[:,2]-cz],1); r=np.maximum(np.linalg.norm(o,axis=1),1e-4); dirn=o/r[:,None]; r0=np.interp(s,np.linspace(0,1,6),[np.percentile(r[np.abs(s-k)<.2],80) for k in np.linspace(0,1,6)])
            arc=[4.2,4.5,4.6,3.9,2.6][i]*W5/10; R=rad[i]*toe; st=u2[t][s<.2].mean(); arc=arc-.3; st=min(st,arc-(2.9 if i==0 else 3.3)*W5/10); ln=arc-st
            prof=R*(.93+.11*np.exp(-((s-.62)/.30)**2)); capn=np.sqrt(np.clip(1-np.clip((s-.66)/.34,0,1)**2,0,1)); 
            rel=np.clip(r/np.maximum(r0,1e-3),0,1.15); nr=prof*np.where(s>.66,np.minimum(rel,1)*capn.clip(.0),rel)
            hz=R*(1.02+.28*np.exp(-((s-.35)/.28)**2))                         # the knuckle stands up, the tip comes down
            nq=np.stack([arc-ln+ln*s,pos[i]+dirn[:,0]*nr,np.maximum(hz+dirn[:,1]*nr*.98,.02)],1)
            k=ss(-.12,.16,s)[:,None]; Q[t]=Q[t]*(1-k)+nq*k
            und=np.clip(-dirn[:,1],0,1); pad[ft[t]]=np.maximum(pad[ft[t]],ss(.45,.75,und)*ss(.30,.5,s))
            tip=np.array([arc-.25*R,pos[i],R*1.02]); tips.append((ball*[1,1,0]+d*tip[0]+x_*tip[1]+[0,0,tip[2]],d,np.array([0,0,1.]),'toe%d'%i,sd,R))
        # no step where the toes leave the foot, no creases left from the pawn's own toes
        At=A[ft][:,ft]; dg=np.maximum(np.asarray(At.sum(1)).ravel(),1); Wm=sp.diags(1/dg)@At; tm=np.zeros(len(ft),bool); band=np.zeros(len(ft),bool)
        for t in toes: s=(u[t]-u[t].min())/(u[t].max()-u[t].min()); tm[t]=True; band[t]=s<.10
        near_=band.copy()
        for _ in range(13): near_=near_|((At@near_.astype(float))>0)&(~tm|band)
        for _ in range(3): Q=np.where((tm&~near_)[:,None],.6*Q+.4*(Wm@Q),Q)
        P0=np.stack([u2,v2,z2],1); dQ=Q-P0; Lq=(Wm-sp.eye(len(ft))).tocsr(); Mq=(Lq.T@Lq+.002*Lq.T).tocsr(); a_=np.where(near_)[0]; b_=np.where(~near_)[0]; dQ[a_]=sl.spsolve(Mq[a_][:,a_].tocsc(),-(Mq[a_][:,b_]@dQ[b_])); Q=P0+dQ; near_=band
        for _ in range(3): Q=np.where(near_[:,None],.5*Q+.5*(Wm@Q),Q)
        Q[:,2]=np.maximum(Q[:,2],.0)
        Y[ft]=ball*[1,1,0]+Q[:,:1]*d+Q[:,1:2]*x_+np.c_[Q[:,2]*0,Q[:,2]*0,Q[:,2]]
        so=(z<.9)&(V[ft]@d>-1e9); main=ss(4.2,3.2,np.hypot((u+1.0)*1.35,v))*(z<1.0); pad[ft]=np.maximum(pad[ft],main*(pad[ft]<.5)); 
        heel=ss(3.0,2.2,np.hypot(u+14.0,v))*(z<.9)*.0; pad[ft]=np.maximum(pad[ft],heel)
    return Y,pad,tips
def claws(tips,ln=(1.55,1.55)):
    P=[];F=[];n=0
    for p,d,up,f,sd,r in tips:
        toe=f.startswith('toe'); L=(ln[1] if toe else ln[0]); R=.24 if toe else .30; d=d/np.linalg.norm(d); up=up-(up@d)*d; up/=np.linalg.norm(up); sx=np.cross(d,up); a0=p+up*r*(.28 if toe else .42)-d*(.45 if toe else .62)
        m,k=12,10
        for i in range(m):
            t=i/(m-1); an=t*1.35; c=a0+d*L*np.sin(an)/1.0*.95-up*L*(1-np.cos(an))*.75; tn=d*np.cos(an)-up*np.sin(an); u2=np.cross(sx,tn); rr=R*(1-t**1.6)+.012
            for j in range(k): b=2*np.pi*j/k; P.append(c+sx*np.cos(b)*rr*.62+u2*np.sin(b)*rr*1.25)
        for i in range(m-1):
            for j in range(k): F.append([n+i*k+j,n+i*k+(j+1)%k,n+(i+1)*k+(j+1)%k,n+(i+1)*k+j])
        n+=m*k
    return np.array(P),F
if __name__=='__main__':
    import json
    for sex,o in(('CreatorFemale','F'),('CreatorMale','M')):
        D=np.load(sex+'.npz'); V=D['body_co'].astype(float)*100; FF=faces(D,'body'); T=tri(FF); B={b:p*100 for b,p in zip(D['bones'],D['bh'])}; g=list(D['body_g']); _,A=lap(len(V),T)
        Y,pad,t1=hands(V,D['body_w'],g,B,None); Y2,pad2,t2=feet(V,A,B,D['body_w'],g); Y=Y+Y2-V; pad=np.maximum(pad,pad2); cp,cf=claws(t1+t2)
        col=np.array([.42,.40,.38])*(1-pad[:,None])+np.array([.25,.10,.09])*pad[:,None]
        f=B['foot_l']; h=B['middle_01_l']
        for n,vw,at in(('ft',dict(top=(0,65),front=(-15,20),side=(70,12),sole=(0,-70)),f+[0,-6,-4]),('hd',dict(front=(0,10),top=(0,80),inside=(-75,-5),low=(-20,-50)),h)):
            ff=[q for q in FF if ((V[q][:,2]<16).all() and (V[q][:,0]>0).all())] if n=='ft' else [q for q in FF if (V[q][:,0]>34).all()]
            scene(n+o,dict(body=(Y/100,ff,(.5,.5,.5)),cl=(cp/100,cf,(.05,.045,.04))),vw,at/100,.62,res=[500,500],spp=12); Z=dict(np.load(n+o+'_s.npz',allow_pickle=True)); Z['body_c']=col; np.savez(n+o+'_s.npz',**Z)
