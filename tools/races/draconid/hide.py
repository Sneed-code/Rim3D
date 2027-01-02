"""The draconids' skin by rules: big raised scales, overlapping belly plates (V-shaped on men; women's bellies are smooth), colours.
field(Q,NQ,tri,bary) gives each point of skin its height (cm), colour masks and gloss."""
import os; os.environ['KIN']='lizard'
import numpy as np
from lizard import zones,seeds,Laid,noise,unit,ss,_own
from scipy.spatial import cKDTree as KT
class Hide:
    def __init__(s,sex,G,P,N,T,D):
        """P: shaped body in cm, bind pose, head drawn up to its worn size"""
        w=sex=='f'; s.w=w; s.P,s.N,s.T=P,N,T; nm='CreatorFemale' if w else 'CreatorMale'; G=dict(G); G['D']=D; Z=zones(nm,{**G,'Y':G['Y']},P,N,None); g=list(D['body_g']); W=D['body_w']; ix=lambda *a:W[:,[i for i,q in enumerate(g) if q.startswith(a)]].sum(1); B={b:p*100 for b,p in zip(D['bones'],D['bh'])}; n=len(P); V=D['body_co']*100.
        hd=np.clip(ix('head'),0,1)*ss(-17,-11,G['V'][:,2]+.0*V[:,2]); nk=np.clip(ix('neck','head')-hd,0,1); trunk=np.clip(ix('spine','pelvis','clav','breast','belly','butt'),0,1); arm=ix('upperarm','arm_soft'); fore=ix('lowerarm'); hand=ix('hand'); fing=ix('thumb','index','middle','ring','pinky'); thigh=ix('thigh'); calf=ix('calf'); foot=ix('foot','ball'); arms=arm+fore+hand+fing; legs=thigh+calf+foot
        x,y,z=P.T; ax=np.abs(x); ny,nz=N[:,1],N[:,2]; back=ss(-.25,.45,ny); front=ss(.05,-.55,ny); sgn=np.sign(V[:,0])
        outer=np.where(arms>.5,ss(-.55,.15,nz*.9+.5*ny),ss(-.62,.05,sgn*N[:,0]*.95+.45*ny-.10*front)); s.outer=outer
        S=np.full(n,1.4); H=np.full(n,.16)
        def put(m,a,b):
            nonlocal S,H
            m=np.clip(m,0,1); S=S*(1-m)+a*m; H=H*(1-m)+b*m
        k=1.4 if not w else 1.05; hk=1.75 if not w else .9
        put(trunk,1.75+.45*back,.20+.06*back); put(nk,1.25+.35*back,.17); put(arm,2.05,.24); put(fore,1.65,.22); put(hand,.62,.09); put(fing,.42,.06); put(thigh,2.15,.25); put(calf,1.75,.22); put(foot*ss(-.2,.5,nz),1.05,.15); put(foot*ss(-.1,-.7,nz),.5,.05)
        V_=G['V']; near=G['near']; Y=G['Y']-G['lift']; er=G['er']; yy,zz=Y[:,1],Y[:,2]; put(hd,.80,.10); put(hd*ss(-2,-6,yy),.42,.045); put(hd*ss(2.9,1.5,er),.34,.045); put(hd*ss(.2,1.,G['lip']),.40,.05); put(hd*ss(-10,-13,zz+.2*yy),.75,.09); put(hd*ss(4,8,yy),1.1,.13)
        jn=Z['jn']; put(jn*.55,.9,.11); groin=np.exp(-((V[:,2]-B['thigh_l'][2])/8.)**2)*ss(9,5,np.abs(V[:,0]))*ss(.2,-.3,ny); put(groin*.9,.45,.05); br=ix('breast') if w else 0*x
        s.Z=Z; Z['N']=N; sc=1+(k-1)*(1-hd)*(1-.7*np.clip(hand+fing+foot,0,1)); Z['S']=S*sc; Z['asp']=np.full(n,.94); Z['keel']=np.ones(n)*.5; s.H=H*hk
        # the pale belly: how far to the side it reaches, by height
        zn,zp=B['neck_01'][2],B['pelvis'][2]; s.zn,s.zp=zn,zp; s.zt=B['thigh_l'][2]; f=(V[:,2]-zp)/(zn-zp)
        if w: half=np.interp(f,[-.25,0,.15,.35,.55,.8,.95,1.1,1.5],[3.5,7.5,8.5,7.6,7.0,11,10,6.2,5.5])
        else: half=np.interp(f,[-.25,0,.15,.4,.62,.8,.92,1.05,1.5],[4,8.5,10,10,10.,10.5,10.5,9,8.5])
        s.half=half; bl=(trunk+nk+hd*ss(-9.5,-12,zz+.25*np.minimum(yy,0))*ss(-9,-5,yy))*front*(1-np.clip(arms,0,1)); s.bl=np.clip(bl,0,1); s.ax0=ax; s.f=f; s.trunk=np.clip(trunk+nk,0,1); s.hd=hd; s.nk=nk; s.br=br; inner=np.clip((arm*ss(9,15,np.minimum(*[np.linalg.norm(V-B['upperarm'+q_],axis=1) for q_ in('_l','_r')]))+fore*(.9 if w else .35))*(1-outer)+(thigh+calf*(.8 if w else .25))*(1. if w else .85)*ss(.35,-.35,sgn*N[:,0]+.25*ny)*ss(.45,-.1,ny),0,1); s.inner=inner*(1-.0*foot); s.sole=np.clip(foot*ss(-.25,-.75,nz)+(hand+fing)*ss(.35,-.35,nz)*.35,0,1); s.back=back; s.vz=V[:,2]; s.vx=np.abs(V[:,0]); s.jaw=hd*ss(-.15,-.75,nz)*(G['mv']>.3); s.er=np.where(near,er,9); s.bare=np.maximum(Z['bare'],0); s.ins=(G['ins']&near).astype(float); s.nos=G['nostril']; s.lipm=G['lip']; s.hue=np.clip(.0+fore*.35+calf*.25+hd*.3,0,1)
        rng=np.random.default_rng(5); kb=seeds(P,T,Z,rng,8); s.L=Laid(P,T,Z,*kb); import lattice; gz=lambda *a:ix(*a); sd=V[:,0]; zl={'trunk':trunk+nk,'rest':hd+hand+fing+foot}
        for q_,sg in(('_l',1),('_r',-1)): zl['arm'+q_]=(arm+fore)*(sd*sg>0); zl['leg'+q_]=(thigh+calf)*(sd*sg>0)
        ca,cl,ct=(16,18,36) if not w else (16,20,38); cnt={'trunk':(ct,['neck_01','pelvis'])}; cnt.update({'arm'+q_:(ca,['upperarm'+q_,'lowerarm'+q_,'hand'+q_]) for q_ in('_l','_r')}); cnt.update({'leg'+q_:(cl,['thigh'+q_,'calf'+q_,'foot'+q_]) for q_ in('_l','_r')}); s.L=lattice.lay(P,N,T,zl,B,s.L,s.L.sz,cnt); s.num=rng.random(len(s.L.C)).astype('f4'); s.tilt=rng.normal(0,1,(len(s.L.C),2)); nC=len(s.L.C); d_,j_=KT(P).query(s.L.C,k=3); w_=1/(d_+.05)**2; w_/=w_.sum(1,keepdims=True); atC=lambda q:(q[j_]*w_).sum(1); s.r1,s.r2,s.r3=rng.random((3,nC)); s.L.off=rng.normal(0,.085,nC)*(1-.5*atC(hd))
        s.in_c=atC(s.inner); s.bl_c=atC(s.bl); s.ax_c=np.abs(s.L.C[:,0]); s.hf_c=atC(s.half)
        # cross plates: along toes and instep, along each finger; cm of run, plate length, how much
        run=np.zeros(n); mk=np.zeros(n); ln=np.ones(n)
        for q_,sg in(('_l',1),('_r',-1)):
            an,ba=B['foot'+q_],B['ball'+q_]; d_f=unit((ba-an)*[1,1,0]); m=(foot+calf>.3)&(sd*sg>0); u=(P-an)@d_f; hh=P[:,2]-P[m,2].min(); wdt=np.abs((P-an)@np.array([-d_f[1],d_f[0],0])); bl_=np.linalg.norm((ba-an)*[1,1,0]); run=np.where(m,u*1.-hh*1.0-.55*wdt*ss(bl_+2,bl_-1,u),run); up=ss(-.05,.45,nz+.9*np.clip(-ny,0,1)*ss(4,9,hh)); mk=np.where(m,foot*up*ss(-2,1.5,u)*np.maximum(ss(4.6,2.8,wdt),ss(bl_-.5,bl_+2.5,u))+np.clip(foot+calf,0,1)*ss(20,13,hh)*ss(4,7,hh)*ss(.25,.75,-ny)*.9*ss(4.2,2.6,wdt),mk); ln=np.where(m,np.where(u>6,1.75,2.5)*(1. if not w else .85),ln)
            for fi in('thumb','index','middle','ring','pinky'):
                J=[B[f'{fi}_0{i}{q_}'] for i in(1,2,3)]; wf=ix(fi)*(sd*sg>0); m=wf>.35; e=unit(J[2]-J[0]); u=(P-J[0])@e; hb_=unit(B['middle_01'+q_]-B['hand'+q_]); up=ss(-.2,.35,nz*.8-.3*ny); run=np.where(m,u,run); ln=np.where(m,1.0 if not w else .8,ln); mk=np.where(m,ss(.35,.8,wf)*up,mk)
        s.run,s.mk,s.ln=run,np.clip(mk,0,1),ln
        import scipy.sparse as sp; E_=np.r_[T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]; M_=sp.coo_matrix((np.ones(2*len(E_)),(np.r_[E_[:,0],E_[:,1]],np.r_[E_[:,1],E_[:,0]])),shape=(n,n)).tocsr(); M_.data[:]=1; M_=sp.diags(1/np.maximum(np.asarray(M_.sum(1)).ravel(),1))@M_; q_=P.copy()
        for _ in range(14): q_=q_*.4+.6*(M_@q_)
        cv=((q_-P)*N).sum(1)
        for _ in range(4): cv=M_@cv
        s.cv=cv; s.fold=ss(.06,.50,cv)*(1-hd)      # in a deep fold scales and plates lie flat, or they would run through each other
        s.rid=__import__('browform').fine(sex,G,P,N,G['V'][0]-V[0]); s.vmz=s.hd*ss(1.5,-4,yy); print(sex,nC,'scales')
    def on(s,q,t,b): return (q[s.T[t]]*(b[...,None] if q.ndim>1 else b)).sum(1)
    def field(s,Q,NQ,t,b):
        """Each scale is a shingle: it lies under the one before it and stands up at its hind edge, where the step throws its own shade; height, shade, tint and gloss all come from that one form"""
        g=lambda q:s.on(q,t,b); n=len(Q); hd=g(s.hd); mz=g(s.vmz); wob=np.c_[noise(Q,2.1,51),noise(Q,2.1,52),noise(Q,2.1,53)]-.5; fin=np.c_[noise(Q,.55,54),noise(Q,.55,55),noise(Q,.55,56)]-.5
        I,O=s.L.at(Q+(wob*1.1+fin*.22)*(1-.6*hd)[:,None],NQ,None,14); a,c,e,_=O.T; num=s.num[I]; r1,r2,r3=s.r1[I],s.r2[I],s.r3[I]; H=g(s.H); sz=s.L.sz[I]; body=1-hd
        # some scales are split by an old crack across or along them
        k=(r3>.90)&(hd<.5); cr=np.where(r2>.5,c+.28*(r1-.5)+.16*np.sin(a*3+r1*9),a+.5*(r1-.5)+.16*np.sin(c*3+r1*9)); crack=np.where(k,ss(.075,.0,np.abs(cr)),0)*ss(.02,.2,e)
        rise=ss(-1.05,.95,a+.12*(r1-.5)); rim=ss(-.02,.17,e)**.8; dome=np.sqrt(np.clip(1-.75*c*c-.35*a*a,.02,1)); fine=noise(Q,.10,5)-.5; grit=noise(Q,.24,6)-.5; fold=noise(np.c_[c*5.+num*90,a*1.4,num*50],1.,57)-.5; ring_=np.sin((np.hypot(a-.3,c)*3.1+noise(Q,.7,8)*.7)*2*np.pi)
        h=H*(rim*(.18+.42*rise+.66*dome+.10*(s.tilt[I,0]*a+s.tilt[I,1]*c))*(1-.55*crack)+.11*fold*rim+.07*grit+.055*fine+.022*ring_*rim); h=h*(1. if not s.w else .78)*(1-.52*hd)*(1-.45*mz)*(1-.7*g(s.fold))
        gap=(1-ss(.0,.050,e))*(.55+.45*ss(-.2,.7,a)); gap=np.maximum(gap,.75*crack); shade=ss(.15,-.95,a)*ss(.9,.0,e+.25)*.55+.35*(1-ss(0,.22,e)); gap=gap*(1-.62*hd); shade=shade*(1-.6*hd)
        # cross plates on toes, instep and fingers
        mk=g(s.mk); 
        if (mk>.02).any():
            ln=g(s.ln); u=(g(s.run)+.5*(noise(Q,2.6,58)-.5)+.12*(noise(Q,.6,59)-.5))/ln; i2=np.floor(u); f2=u-i2; w2=ss(.30,.62,mk+.25*(noise(Q,1.6,60)-.5)); rb=np.mod(np.sin(i2*7.7+3.)*917.3,1); hp=H*(1.55 if not s.w else 1.1)*(.30+.75*f2**.8)*ss(0,.05,f2)*ss(0,.055,1-f2)+H*(.14*(noise(Q*[1,1,1],.5,61)-.5)+.07*fine)+.0; gp=np.maximum(ss(.07,0,f2),ss(.05,0,1-f2)); sh2=.75*ss(.5,.0,f2)
            h=h*(1-w2)+hp*w2; gap=gap*(1-w2)+gp*w2; shade=shade*(1-w2)+sh2*w2; num=num*(1-w2)+rb*w2; rise=rise*(1-w2)+f2*w2; rim=rim*(1-w2)+w2*(1-gp)
        # belly
        ax=np.abs(Q[:,0]); hf=g(s.half); bl=g(s.bl); f=g(s.f); vz=g(s.vz); pr=np.clip(s.in_c[I]*1.05+.42*(r1-.5),0,1); ps=np.clip(g(s.inner)+.3*(noise(Q,3.,31)-.5),0,1)
        if s.w:
            edge=ax-hf+3.2*(noise(Q,3.2,3)-.5)+1.3*(r1-.5); belly=np.clip(bl*ss(2.2,-2.0,edge),0,1); cr=np.abs(np.sin((Q[:,2]*.9+1.6*(noise(Q,4.,21)-.5)*2)*np.pi/2.1)); hx=noise(Q,.42,71)-.5; p2=noise(Q,.16,22); hb_k=.5; net=ss(.09,0,np.abs(noise(Q*[1,1,1.5],.55,72)-.5)); net2=ss(.07,0,np.abs(noise(Q,1.15,73)-.5))
            hb=.05*(noise(Q,.9,23)-.5)+.045*hx+.022*(p2-.5)-.045*net-.055*net2-.03*ss(.10,0,cr)*noise(Q,2.5,24); hb=hb*hb_k; lineb=.08*net+.12*net2+.12*ss(.12,0,cr)*noise(Q,2.5,24); shb=.10*net2; lb=.90+.20*noise(Q,1.3,25); fadeh=1-ss(.15,.85,belly); ib=num
        else:
            fg=np.linspace(-.6,1.8,600); zg=np.array([s.zp+q*(s.zn-s.zp) for q in fg]); ug=np.r_[0,np.cumsum(np.diff(zg)/np.interp(fg[1:],[-.2,.5,.85,1.,1.5],[4.6,5.0,5.0,3.1,2.6]))]; u=np.interp(vz-ax*np.interp(f,[0,.5,.9,1.1,1.3],[.62,.70,.80,.45,.25]),zg,ug)+.16*(noise(Q,6,4)-.5)+.05*(noise(Q,.9,74)-.5); i_=np.floor(u); fr=u-i_; ib=np.mod(np.sin(i_*12.99)*437.5,1); ib2=np.mod(np.sin(i_*5.1+np.sign(Q[:,0])*2.)*733.1,1)
            hfj=hf*(.82+.42*ib2); belly=np.clip(bl*ss(.55,-.35,ax-hfj+.9*(fr-.5)*-1.5),0,1); sg_=ax-hf*(.50+.14*ib2)+1.1*(fr-.5); cut=ss(.16,0,np.abs(sg_)+.05*(noise(Q,.5,75)-.5)); cut2=ss(.10,0,np.abs(ax-hf*(.20+.10*ib))+.16*(noise(Q,.8,76)-.35))*(ib>.62)
            body_=(1-fr)**.75; hb=.88*(.20+.80*body_)*ss(0,.045,1-fr)*ss(0,.055,fr)*(1-.55*cut)*(1-.25*cut2)+.12*(noise(Q*[.35,1,1.6],.35,27)-.5)+.07*(noise(Q,1.0,26)-.5)+.045*(noise(Q,.13,28)-.5)+.05*(noise(Q*[3.2,1,.45],.8,77)-.5); lineb=np.maximum(ss(.065,0,fr),.8*ss(.95,1.,fr)); lineb=np.maximum(lineb,np.maximum(.85*cut,.5*cut2)); shb=.85*ss(.45,1.,fr)+.25*cut; hb=hb*(1-.8*g(s.fold)); lb=(.74+.34*(1-fr))*(.86+.26*ib)*(1-.0*cut); fadeh=1-ss(.35,.65,belly)
        h=h*fadeh+hb*(1-fadeh); gap=gap*fadeh+lineb*(1-fadeh); shade=shade*fadeh+shb*(1-fadeh)
        side=np.zeros(n) if s.w else np.clip(s.bl_c[I]*ss(1.55,.95,s.ax_c[I]/s.hf_c[I]+.30*(r1-.5)),0,1)*.75      # scales beside the belly turn pale one by one
        pale=np.maximum(belly,np.maximum(ss(.38,.95,.62*pr+.38*ps)*(.90 if s.w else .74),side)); sole=g(s.sole); pale=np.maximum(pale,.75*sole); pale=np.maximum(pale,(.85 if s.w else .0)*g(s.jaw)*ss(-.1,.3,bl))
        if s.w: soft=ss(.45,.95,pale)*.65; h=h*(1-soft)+hb*soft*(1-fadeh*0); gap=gap*(1-.6*soft); shade=shade*(1-.6*soft)
        er=g(s.er); lid=ss(1.3,1.0,er); quiet=ss(.95,1.25,er)*(1-.6*g(s.nos))*(1-.75*g(s.lipm)*ss(.55,1.,g(s.lipm))); h=h*quiet; ins=g(s.ins)
        # leathery wrinkles on the muzzle, along it
        rh=np.zeros(n); rm=np.zeros(n); rg=np.zeros(n); hm=np.where((hd>.02)&(quiet>.01))[0]
        if len(hm):
            for kd,wd_,hh_,ln_,lp in s.rid:
                d_,j_=kd.query(Q[hm],distance_upper_bound=3.); ok=np.isfinite(d_); q_=hm[ok]; d_,j_=d_[ok],j_[ok]; rr=d_/wd_[j_]; up_=hh_[j_]*(1-np.sqrt(np.clip(rr,0,1)**2+.02)*.99).clip(0)*1.0; ph=ln_[j_]/lp+.30*rr; fp=np.abs(ph-np.round(ph))*lp; sm=ss(.11,.02,fp)*ss(1.,.7,rr); up_=up_-.10*sm*ss(.1,.4,hh_[j_]); tk=up_>rh[q_]; rh[q_]=np.maximum(rh[q_],up_); m_=ss(1.,.72,rr)*ss(.08,.3,hh_[j_]); rg[q_]=np.where(m_>rm[q_],sm,rg[q_]); rm[q_]=np.maximum(rm[q_],m_)
            qd=ss(1.0,1.3,er)*hd; h=h*(1-.72*rm)+rh*qd+rm*.03*(grit+fine); gap=np.maximum(gap*(1-.8*rm),.75*rg*rm); shade=shade*(1-.7*rm)
        wr=np.abs(noise(Q*[1.5,.55,1.3],.8,78)-.5); h=h-hd*quiet*(.02 if s.w else .05)*ss(.07,0,wr)*(.4+mz)+hd*quiet*.025*(noise(Q,.2,79)-.5)
        mot=noise(Q,1.5,80)-.5; spk=ss(.70,.86,noise(Q,.30,81)) if not s.w else np.maximum(ss(.70,.86,noise(Q,.30,81)),1.6*ss(.80,.60,r1+.0)*0+2.2*ss(.90,.94,r3)*ss(.5,.2,np.hypot(a,c)))*ss(.3,.6,noise(Q,9,83)+.15); tone=(1+.36*(num-.5)*(fadeh+.0))*(.86+.28*noise(Q,7,9))*(1+.30*mot)*(1+.24*grit+.16*fine)*(1+.22*fold*rim); tone=tone*(1-.45*hd)+.45*hd*(1+.25*mot+.14*grit); lit=np.maximum(rise*rim*fadeh*(1-.3*hd),rm*.95)
        if not s.w:      # the crease under the breast muscles
            xq=g(s.vx); fq=(g(s.f)*(s.zn-s.zp)+s.zp-s.zt)/(s.zn-s.zt); lo_=.703-.165*np.clip(1-(np.abs(xq-10.6)/11.)**3.2,0,1)**.357; dl=(fq-lo_)*(s.zn-s.zt)+.5*(noise(Q,3.,84)-.5); cr_=np.exp(-(dl/1.15)**2)*ss(1.5,4.,xq)*ss(21.,17.,xq)*np.clip(1-g(s.back)*2,0,1)*np.clip(g(s.trunk),0,1); h=h-.45*cr_; lit=lit*(1-.8*cr_); tone=tone*(1-.72*cr_)*(1-.38*ss(-7,0,dl)*ss(1.,0,dl)*(cr_>-1)*ss(1.5,4.,xq)*ss(21.,17.,xq)*np.clip(1-g(s.back)*2,0,1)*np.clip(g(s.trunk),0,1)); gap=np.maximum(gap,.5*cr_**2)
        cv=g(s.cv); tone=tone*(1-.50*ss(.03,.55,cv)+.16*ss(.05,.5,-cv)); lit=np.clip(lit+.25*ss(.05,.5,-cv)*(1-belly),0,1.1); lb=lb*(1-.45*ss(.03,.55,cv))
        return dict(h=h*(1-ins),gap=np.clip(gap*quiet,0,1),shade=np.clip(shade*quiet,0,1),pale=pale,tone=tone*np.where(belly>.5,lb,1),high=lit,num=num,tint=(r2*fadeh+.5*(1-fadeh))*(1-.5*hd)+.27*hd,spk=spk*rim*(1-gap),ins=ins,nos=g(s.nos),lid=lid,hue=g(s.hue),back=g(s.back),n2=noise(Q,11,40),belly=belly,grain=grit+.6*fine,hd=hd)
lin=lambda c:np.where(np.array(c)/255.<.04045,np.array(c)/255./12.92,((np.array(c)/255.+.055)/1.055)**2.4)
COL=dict(
 ash=dict(base=lin((66,62,62)),two=lin((44,41,43)),dark=lin((12,10,11)),pale=lin((132,118,108)),paled=lin((78,66,58)),web=lin((116,40,28)),horn=lin((74,66,58)),hornd=lin((30,26,24)),claw=lin((26,23,22)),spike=lin((92,36,26)),iris=lin((240,110,20))),
 green=dict(base=lin((62,92,54)),two=lin((44,70,44)),dark=lin((16,26,14)),pale=lin((186,178,130)),paled=lin((120,110,70)),web=lin((120,112,50)),horn=lin((128,116,90)),hornd=lin((64,56,42)),claw=lin((36,32,26)),spike=lin((48,72,40)),iris=lin((226,190,40))),
 bronze=dict(base=lin((138,96,46)),two=lin((106,70,34)),dark=lin((38,24,10)),pale=lin((196,174,132)),paled=lin((128,104,70)),web=lin((96,60,34)),horn=lin((92,78,62)),hornd=lin((44,36,28)),claw=lin((32,27,23)),spike=lin((96,62,30)),iris=lin((120,190,90))),
 white=dict(base=lin((166,164,158)),two=lin((138,138,138)),dark=lin((62,60,62)),pale=lin((194,186,178)),paled=lin((140,126,120)),web=lin((126,128,148)),horn=lin((94,90,88)),hornd=lin((46,44,44)),claw=lin((40,37,36)),spike=lin((126,128,136)),iris=lin((120,180,226))),
 red=dict(base=lin((120,50,41)),two=lin((96,38,34)),dark=lin((46,12,10)),pale=lin((186,164,136)),paled=lin((120,92,66)),web=lin((98,44,44)),horn=lin((138,120,94)),hornd=lin((84,68,50)),claw=lin((34,27,24)),spike=lin((98,34,30)),iris=lin((235,170,20))),
         blue=dict(base=lin((62,79,119)),two=lin((46,58,97)),dark=lin((18,26,58)),pale=lin((188,172,166)),paled=lin((168,138,134)),web=lin((108,94,136)),horn=lin((140,122,98)),hornd=lin((86,72,54)),claw=lin((38,31,27)),spike=lin((48,64,112)),iris=lin((240,176,24))))
def paint(f,C):
    """linear colour and gloss: every scale has its own red between three, darker where the one before lies over it, lighter and worn towards its free edge"""
    m=lambda a,b,t:np.asarray(a)*(1-t[:,None])+np.asarray(b)*t[:,None]; n=len(f['gap']); g=lambda k,d=0.:np.asarray(f[k]) if k in f else np.full(n,d); tint=g('tint',.5); sh=g('shade'); base=np.array(C['base']); two=np.array(C['two']); warm=base*np.array([1.22,1.30,1.18]); deep=two*np.array([.72,.66,.80])
    c=m(two,base,np.clip(.25+.9*(tint-.2)+.5*(.5-f['n2']),0,1)); c=m(c,warm,ss(.68,1.,tint)*.8); c=m(c,deep,np.maximum(ss(.26,.0,tint)*.48,.35*ss(.55,.9,f['n2']))); c=c*f['tone'][:,None]; hi=f['high']; c=c*(.82+.50*hi)[:,None]; c=m(c,warm*1.25,.30*ss(.72,1.,hi)); c=m(c,np.minimum(warm*1.9+.03,.9),.30*g('spk')*hi)
    p=m(C['pale'],C['paled'],np.clip(.12+.45*(1-f['tone'])*2+.25*sh+.25*ss(.5,.9,f['n2']),0,1))*np.clip(f['tone'],.6,1.3)[:,None]; c=m(c,p,f['pale'])
    c=m(c,c*(np.array(C['dark'])/np.maximum(np.array(C['base']),1e-3)*.5+.18),sh*.85); dk=m(np.tile(C['dark'],(n,1))*.75,np.tile(C['paled']*.34,(n,1)),f['pale']); c=m(c,dk,f['gap']*.93); c=m(c,np.tile(C['dark']*.5,(n,1)),f['ins']); c=m(c,np.tile(C['dark']*.3,(n,1)),ss(.35,.9,f['nos'])); c=m(c,c*.35,f['lid']*.8)
    return np.clip(c,0,1),np.clip(.30+.10*g('hd')-.11*hi+.28*f['gap']+.14*sh+.20*g('grain')-.10*g('spk')+.10*(f['n2']-.5)+.05*f['pale'],.16,.95)
