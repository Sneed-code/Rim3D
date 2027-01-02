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
        zn,zp=B['neck_01'][2],B['pelvis'][2]; s.zn,s.zp=zn,zp; f=(V[:,2]-zp)/(zn-zp)
        if w: half=np.interp(f,[-.25,0,.15,.35,.55,.8,.95,1.1,1.5],[3.5,7.5,8.5,7.6,7.0,11,10,6.2,5.5])
        else: half=np.interp(f,[-.25,0,.15,.4,.62,.8,.92,1.05,1.5],[4,8.5,10,10,10.5,16,15,9,8.5])
        s.half=half; bl=(trunk+nk+hd*ss(-9.5,-12,zz+.25*np.minimum(yy,0))*ss(-9,-5,yy))*front*(1-np.clip(arms,0,1)); s.bl=np.clip(bl,0,1); s.ax0=ax; s.f=f; s.trunk=np.clip(trunk+nk,0,1); s.hd=hd; s.nk=nk; s.br=br; inner=np.clip((arm*ss(9,15,np.minimum(*[np.linalg.norm(V-B['upperarm'+q_],axis=1) for q_ in('_l','_r')]))+fore*(.9 if w else .35))*(1-outer)+(thigh+calf*(.8 if w else .25))*(1. if w else .85)*ss(.35,-.35,sgn*N[:,0]+.25*ny)*ss(.45,-.1,ny),0,1); s.inner=inner*(1-.0*foot); s.sole=np.clip(foot*ss(-.25,-.75,nz)+(hand+fing)*ss(.35,-.35,nz)*.35,0,1); s.back=back; s.vz=V[:,2]; s.jaw=hd*ss(-.15,-.75,nz)*(G['mv']>.3); s.er=np.where(near,er,9); s.bare=np.maximum(Z['bare'],0); s.ins=(G['ins']&near).astype(float); s.nos=G['nostril']; s.lipm=G['lip']; s.hue=np.clip(.0+fore*.35+calf*.25+hd*.3,0,1)
        rng=np.random.default_rng(5); kb=seeds(P,T,Z,rng,8); s.L=Laid(P,T,Z,*kb); import lattice; gz=lambda *a:ix(*a); sd=V[:,0]; zl={'trunk':trunk+nk,'rest':hd+hand+fing+foot}
        for q_,sg in(('_l',1),('_r',-1)): zl['arm'+q_]=(arm+fore)*(sd*sg>0); zl['leg'+q_]=(thigh+calf)*(sd*sg>0)
        ca,cl,ct=(16,18,36) if not w else (16,20,38); cnt={'trunk':(ct,['neck_01','pelvis'])}; cnt.update({'arm'+q_:(ca,['upperarm'+q_,'lowerarm'+q_,'hand'+q_]) for q_ in('_l','_r')}); cnt.update({'leg'+q_:(cl,['thigh'+q_,'calf'+q_,'foot'+q_]) for q_ in('_l','_r')}); s.L=lattice.lay(P,N,T,zl,B,s.L,s.L.sz,cnt); s.num=rng.random(len(s.L.C)).astype('f4'); s.tilt=rng.normal(0,1,(len(s.L.C),2)); print(sex,len(s.L.C),'scales')
    def on(s,q,t,b): return (q[s.T[t]]*(b[...,None] if q.ndim>1 else b)).sum(1)
    def field(s,Q,NQ,t,b):
        g=lambda q:s.on(q,t,b); n=len(Q); lap=np.ones(n,'f4'); I,O=s.L.at(Q,NQ,lap*0,14); a,c,e,_=O.T; num=s.num[I]; H=g(s.H); hd=g(s.hd); sz=s.L.sz[I]
        # a scale: domed, cut off crisply at its edge, a low keel, its hind edge higher than its front
        ed=ss(0,.30,e); dome=np.sqrt(np.clip(1-.62*(a*a+c*c),.05,1)); keel=np.exp(-(c/.22)**2)*ss(-1.1,.3,a); fine=noise(Q,.11,5)-.5; grow=np.sin((np.hypot(a,c)*2.4+noise(Q,.7,8)*.8)*2*np.pi)
        h=H*(ed*(.50+(.34-.16*(1-hd))*dome+(.17+.17*(1-hd))*a+.10*keel*(1-.7*hd)+.07*(s.tilt[I,0]*a+s.tilt[I,1]*c))+.05*fine+.018*grow); gap=1-ss(.02,.22,e)
        # belly
        ax=np.abs(Q[:,0]); hf=g(s.half); bl=g(s.bl); edge=ax-hf+2.2*(noise(Q,3.5,3)-.5)*(1. if s.w else .35); belly=np.clip(bl*ss(1.6 if s.w else .7,-1.6 if s.w else -.7,edge),0,1); f=g(s.f); vz=g(s.vz)
        if s.w:      # smooth, with fine creases and pores
            cr=np.abs(np.sin((Q[:,2]*.9+1.6*(noise(Q,4.,21)-.5)*2)*np.pi/2.1)); p2=noise(Q,.16,22); hb=.03*(noise(Q,.9,23)-.5)+.014*(p2-.5)-.016*ss(.10,0,cr)*noise(Q,2.5,24); lineb=.10*ss(.12,0,cr)*noise(Q,2.5,24); lb=.95+.10*noise(Q,1.3,25); fadeh=1-ss(.0,.75,belly)
        else:
            fg=np.linspace(-.6,1.8,600); zg=np.array([s.zp+q*(s.zn-s.zp) for q in fg]); ug=np.r_[0,np.cumsum(np.diff(zg)/np.interp(fg[1:],[-.2,.5,.85,1.,1.5],[6.,6.4,6.2,3.6,3.0]))]; u=np.interp(vz-.62*ax*np.interp(f,[0,.5,.9,1.1,1.3],[.75,.85,1.05,.6,.35]),zg,ug)+.10*(noise(Q,9,4)-.5); i_=np.floor(u); fr=u-i_; hb=.72*(1-fr)**.8*ss(0,.06,1-fr+0*fr)*ss(.0,.07,fr)+.05*(noise(Q,1.1,26)-.5)+.03*(noise(Q*[.35,1,1.6],.35,27)-.5)+.02*(noise(Q,.14,28)-.5); hb-=.05*ss(1.2,0,np.abs(ax-.55*hf)+3*(noise(Q,2.,29)-.5)-.0)*0; lineb=ss(.10,.0,fr)*.95+ss(.93,1.,fr)*.55; lb=(.80+.28*ss(0,.5,fr))*(.90+.2*np.mod(np.sin(i_*12.99)*437.5,1)); fadeh=1-ss(.25,.55,belly)
        h=h*fadeh+hb*(1-fadeh); gap=gap*fadeh+lineb*(1-fadeh); inner=g(s.inner)*(1-belly); pale=np.clip(np.maximum(belly,ss(.35,.75,inner+.35*(noise(Q,4,31)-.5))*(.92 if s.w else .80)),0,1); pale=np.maximum(pale,.75*g(s.sole)); pale=np.maximum(pale,(.85 if s.w else .0)*g(s.jaw)*ss(-.1,.3,bl))
        if s.w: soft=ss(.3,.85,pale)*.75; h=h*(1-soft)+hb*soft; gap=gap*(1-.7*soft)
        er=g(s.er); lid=ss(1.3,1.0,er); quiet=ss(.95,1.25,er)*(1-.6*g(s.nos))*(1-.75*g(s.lipm)*ss(.55,1.,g(s.lipm))); h=h*quiet; ins=g(s.ins)
        tone=(1+.34*(num-.5)*fadeh)*(.92+.16*noise(Q,7,9))*(.95+.10*noise(Q,.22,10)); wear=ss(.55,.95,dome*ed)*fadeh
        return dict(h=h*(1-ins),gap=np.clip(gap*quiet,0,1),pale=pale,tone=tone*np.where(belly>.5,lb,1),high=wear,num=num,ins=ins,nos=g(s.nos),lid=lid,hue=g(s.hue),back=g(s.back),n2=noise(Q,11,40),belly=belly)
lin=lambda c:np.where(np.array(c)/255.<.04045,np.array(c)/255./12.92,((np.array(c)/255.+.055)/1.055)**2.4)
COL=dict(
 ash=dict(base=lin((66,62,62)),two=lin((44,41,43)),dark=lin((12,10,11)),pale=lin((132,118,108)),paled=lin((78,66,58)),web=lin((116,40,28)),horn=lin((74,66,58)),hornd=lin((30,26,24)),claw=lin((26,23,22)),spike=lin((92,36,26)),iris=lin((240,110,20))),
 green=dict(base=lin((62,92,54)),two=lin((44,70,44)),dark=lin((16,26,14)),pale=lin((186,178,130)),paled=lin((120,110,70)),web=lin((120,112,50)),horn=lin((128,116,90)),hornd=lin((64,56,42)),claw=lin((36,32,26)),spike=lin((48,72,40)),iris=lin((226,190,40))),
 bronze=dict(base=lin((138,96,46)),two=lin((106,70,34)),dark=lin((38,24,10)),pale=lin((196,174,132)),paled=lin((128,104,70)),web=lin((96,60,34)),horn=lin((92,78,62)),hornd=lin((44,36,28)),claw=lin((32,27,23)),spike=lin((96,62,30)),iris=lin((120,190,90))),
 white=dict(base=lin((166,164,158)),two=lin((138,138,138)),dark=lin((62,60,62)),pale=lin((194,186,178)),paled=lin((140,126,120)),web=lin((126,128,148)),horn=lin((94,90,88)),hornd=lin((46,44,44)),claw=lin((40,37,36)),spike=lin((126,128,136)),iris=lin((120,180,226))),
 red=dict(base=lin((122,45,36)),two=lin((98,33,29)),dark=lin((46,12,10)),pale=lin((186,164,136)),paled=lin((120,92,66)),web=lin((98,44,44)),horn=lin((138,120,94)),hornd=lin((84,68,50)),claw=lin((34,27,24)),spike=lin((98,34,30)),iris=lin((235,170,20))),
         blue=dict(base=lin((58,80,124)),two=lin((43,58,102)),dark=lin((18,26,58)),pale=lin((188,172,166)),paled=lin((168,138,134)),web=lin((108,94,136)),horn=lin((140,122,98)),hornd=lin((86,72,54)),claw=lin((38,31,27)),spike=lin((48,64,112)),iris=lin((240,176,24))))
def paint(f,C):
    "linear colour and gloss of skin"
    m=lambda a,b,t:a*(1-t[:,None])+b*t[:,None]; c=m(C['base'],C['two'],np.clip(.55*f['n2']+.35*f['num']-.15+.3*f['back']*0,0,1)); c=c*f['tone'][:,None]; c=c*(1+.28*f['high'][:,None]); p=m(C['pale'],C['paled'],np.clip(.15+.35*(1-f['tone'])*2,0,1))*np.clip(f['tone'],.7,1.2)[:,None]; c=m(c,p,f['pale']); dk=m(np.tile(C['dark'],(len(c),1)),np.tile(C['paled']*.45,(len(c),1)),f['pale']); c=m(c,dk,f['gap']*.88); c=m(c,np.tile(C['dark']*.5,(len(c),1)),f['ins']); c=m(c,np.tile(C['dark']*.3,(len(c),1)),ss(.35,.9,f['nos'])); c=m(c,c*.35,f['lid']*.8); return c,np.clip(np.clip(.42-.10*f['high']+.25*f['gap'],.25,.8)+.11+.10*(f['n2']-.5)*(1-f['gap']),.06,.95)      # hide has a satin gloss, not varnish
