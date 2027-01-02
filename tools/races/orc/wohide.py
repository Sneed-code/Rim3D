"the women's hide: the same skin as the men's with finer lines, drawn on the first woman's head (f0) in the sheet's own pixels. SEX=f python3 wohide.py f0"
import sys,os,numpy as np,lab as L,ref,hide as H,folds,faces as F,solve as Q,relief as R
import orchide as O,wrinkles as WR
from hide import step,noise,cells,blur
def tone(*c): c=np.array(c); return tuple(c),tuple(c*[.52,.52,.45]),tuple(np.minimum(c*1.28+[.07,.065,.075],1))
TONE=dict(f0=tone(.525,.465,.225),f1=tone(.55,.475,.30),f2=tone(.385,.365,.20),f3=tone(.545,.375,.235),f4=tone(.405,.40,.32))
LIPS=dict(f0=((.36,.205,.15),(.53,.335,.25)),f1=((.38,.235,.18),(.49,.325,.25)),f2=((.31,.20,.145),(.44,.295,.215)),f3=((.38,.20,.145),(.55,.315,.23)),f4=((.27,.20,.195),(.39,.295,.28)))
FRONT=[([(0,445),(0,512)],6,-4),([(0,535),(0,590)],6,-2),([(32,462),(33,463)],17,6),([(28,491),(29,492)],15,5),([(22,545),(24,580)],20,3),([(6,478),(50,470)],6,-4),([(6,503),(48,500)],6,-3.5),([(50,452),(58,480),(48,505),(42,545),(36,585)],7,-5),([(66,470),(74,500)],9,3),([(70,533),(80,545)],14,4),([(86,550),(62,568),(44,590)],7,-5),([(62,455),(76,470)],6,-2),([(0,523),(0,525)],4,-7),
 ([(10,300),(55,297),(95,292)],5,4),([(20,290),(52,287)],7,-2),([(0,301),(0,305)],6,-2.5),([(29,262),(12,298)],5,4),([(0,330),(0,362)],6,-5),([(105,345),(112,375)],7,-4),
 ([(54,855),(50,800)],14,6),([(100,800),(104,740)],16,4),([(80,835),(82,760)],8,-3),([(81,872),(81,888)],14,5),([(62,860),(66,895)],6,-4),([(98,850),(97,890)],6,-4),([(81,917),(81,919)],9,3),([(38,680),(62,760)],8,-3),([(90,930),(88,1080)],12,3),([(70,930),(66,1010),(80,1080)],7,-4),([(52,970),(52,985)],14,4)]
BACK=[([(56,352),(42,420)],14,5),([(20,268),(40,298)],11,4),([(40,262),(80,270)],6,-3),([(60,640),(62,740)],6,-3),([(46,790),(48,860)],10,4),([(80,785),(77,850)],10,4),([(63,790),(63,885)],5,-4),([(63,755),(63,765)],9,-3),([(26,480),(60,500)],16,3),([(0,250),(0,455)],6,-5),([(20,385),(14,440)],9,4),([(50,300),(62,328)],16,5),([(72,275),(100,295)],8,-3),([(94,278),(98,284)],16,3),([(12,565),(50,574),(80,560)],6,-5),([(34,345),(66,342)],7,-3)]
ARMS=[([(98,378),(135,402),(148,385)],7,-5),([(118,420),(118,472)],16,5),([(100,480),(118,498),(130,485)],6,-5),([(138,405),(144,470)],6,-3.5),([(150,500),(158,560)],13,4),([(128,500),(136,560),(148,620)],6,-4)]
ARMB=[([(74,300),(80,318),(98,312),(112,290)],6,-5),([(88,320),(90,365)],9,4),([(103,330),(100,370)],10,4),([(112,335),(112,385)],5,-3),([(117,418),(119,422)],7,3),([(135,430),(130,480)],8,3)]
R.FRONT,R.BACK,R.ARMS,R.ARMB,R.BULK=FRONT,BACK,ARMS,ARMB,[]
FINE=[([(6,159),(8,168),(7,176)],1.7,-.4),([(10,150),(17,156),(19,166)],1.5,-.35),([(0,150),(14,147),(30,150)],1.8,-.35),([(0,141),(30,139)],1.8,-.3),([(0,181),(9,180)],1.6,-.4),
 ([(20.5,215),(22.5,221),(21.5,228)],1.4,-1.),([(24,230),(31,239),(38,250)],2.4,-.45),([(22,190),(32,194),(46,192)],1.3,-.35),([(24,195),(36,198)],1.3,-.25),([(58,186),(66,190)],1.2,-.3),([(58,183),(67,183)],1.2,-.3),([(58,189),(64,196)],1.2,-.25),
 ([(4,236),(4,244)],1.8,.15),([(0,235),(0,244)],2.,-.5),([(32,257.5),(35,259)],1.6,-.6),([(0,274),(14,273)],2.4,-.6),([(0,288),(0,300)],2.4,-.25),([(8,247),(18,251)],1.1,.3)]
SIDE=[([(300,640),(262,700)],3.,-.5)]
EAR=[([(272,566),(275,555),(290,545),(310,538),(341,527)],2.4,-3.),([(285,590),(298,580),(302,560),(300,548)],3,1.6),([(270,577),(285,580)],6,-3.),([(264,590),(262,596)],3.,-2.2),([(259,574),(260,580)],3.5,2.),([(344,529),(325,553),(305,580),(292,592),(275,602)],1.8,-1.3)]
SCARS=dict(f4=[([(48,120),(35,140),(22,160)],1.5)]); FRECK=dict(f1=1.,f3=.35)
def clothes(f):
    "a band over the breasts and low briefs, as drawn"
    x=abs(f.p[:,0]); z=f.p[:,2]; k=step(-.05,.05,f.p[:,1]-float(ref.sy(985))); X=x*ref.SF; Xb=x*ref.SS; fz=lambda a,b:ref.fz(np.interp(X,a,b)); sz=lambda a,b:ref.sz(np.interp(Xb,a,b)); mix=lambda a,b:(1-k)*a+k*b
    t1=mix(fz([0,40,70,88],[361,360,364,376]),sz([0,72],[340,339])); b1=mix(fz([0,30,60,82],[441,442,450,459]),sz([0,72],[377,377])); t2=mix(fz([0,40,75,104],[608,600,583,566]),sz([0,30,77],[473,467,463])); b2=mix(fz([0,8,14,22,40,60,90,110],[696,690,680,655,635,618,600,590]),sz([0,6,15,35,60,84],[566,545,520,497,483,479]))
    d=np.maximum(np.minimum(t1-z,z-b1),np.minimum(t2-z,z-b2)); d=np.where(f.s.arm>.02,-1,d); up=z>.0; e=lambda t,b,w:(step(.0,.002,d)*step(w,w-.0015,t-z)+step(0,.002,d)*step(w*.9,w*.9-.0015,z-b),np.exp(-((t-z-w)/.0009)**2)+np.exp(-((z-b-w*.9)/.0009)**2)); a,b_=e(t1,b1,.013),e(t2,b2,.014); band=np.where(up,a[0],b_[0]); st=np.where(up,a[1],b_[1])+np.exp(-(d/.0012)**2)
    ruck=np.where(up&(z>.12),np.exp(-(X/22)**4)*f.front*np.sin((z-.1)*2*np.pi/.017+1.5*noise(f.s.p,.03,95,2))*np.clip((d-.012)/.008,0,1),0); return step(-.0006,.0006,d),np.clip(band,0,1),np.clip(st,0,1),ruck
WK=.62
def make(s,f,o,n,cover=True,me=None,brows=1.,mus=1.):
    N=len(s.p); wp=np.c_[noise(s.p,.012,401,2),noise(s.p,.012,402,2)]*.9; import flesh as FL; old,high=H.heights(s,f,face=False); ex=1.25*FL.field(f.p,f.n,*[f.on(v) for v in FL.parts()]); form=ex-f.on(np.load('flesh_f.npy')); form=mus*form*(1-o.head)+.22*(old-f.form)*(1-o.head)*np.clip(s.on_arm*1.5+.3,0,1)
    fine=1.25*(O.draw(o.a+wp*.4,FINE,o.u)+O.draw(o.b+wp,SIDE,o.v)); ear=1.5*O.draw(o.b,EAR,o.e); broad=0*o.a[:,0]
    arm,leg=s.arm,s.leg; hands=np.maximum(s.palm,s.sole); X,Y=o.a.T; g=lambda x,y,rx,ry:np.exp(-((X-x)/rx)**2-((Y-y)/ry)**2)*o.u
    line=np.interp(X,[0,7.4,16.7,26.8,31.8,33.5],[257.9,256.4,256.2,257.1,257.4,257.6]); lt=np.interp(X,[0,4,8,14,22,29,33.5],[243.6,241.9,241.6,244.4,249.8,254.8,257.3]); lb=np.interp(X,[0,8,16,24,29,33.5],[270.4,269.6,266.8,262,259.4,257.3]); near=o.u*(o.p[:,1]<F.Face('f0').y(150)); ends=step(33.5,25,X); lipu=step(-1.9,1.5,Y-lt-2.2+.8*noise(s.p,.004,78,2))*step(.5,-.5,Y-line)*near*(.35+.65*ends); lipl=step(1.8,-1.8,Y-lb+1.6+.9*noise(s.p,.004,79,2))*(.35+.65*ends)*step(-.5,.5,Y-line)*near; lips=np.clip(lipu+lipl,0,1)*(X<34.5)
    g1,r1=O.swirl(s.p,410,.013,.0036); g2,r2=O.swirl(s.p,420,.030,.0046); keep=(1-.65*step(275,300,o.y)*step(470,400,o.y)*(s.arm<.05))*np.clip(.75+.25*noise(s.p,.05,9),0,1)*(1-.8*hands)*(1-lips)*(1-.8*(s.ears>.5)); hk=1-.72*o.head; f1_,f2_=O.hide(s.p,.56); hide_=o.head*np.clip(.72+.55*noise(s.p,.035,511,2),.25,1.15)*(1-lips)*(1-.7*(s.ears>.5))*(1-.8*np.exp(-(((X-40)/27)**4+((Y-183)/12)**4))*o.u)*(1-.45*np.exp(-((X/14)**2+((Y-216)/12)**2))*o.u); lines=(-.00017*f1_+.00007*f2_)*hide_+((-.00026*g1+.00014*r1)+(-.00030*g2+.00014*r2))*keep*hk
    pore,_=cells(s,.0021,3); pores=-.00008*step(.3,0,pore)*(1-lips); lipc=lips*step(.35,.85,noise(np.c_[s.p[:,0],s.p[:,1]*.1,s.p[:,2]*.1],.0022,66,2)); grain=O.leather(s.p,.0018); gw=np.clip(.80+.35*noise(s.p,.045,451,2),.3,1.2)*(1-lips)*(1-.6*(s.ears>.5))*(1-.8*hands); lump=(.00018*noise(s.p,.012,4,3)+.000085*grain*gw)*(1-lips)
    v=H.veins(s,f,.075,74,.06)*np.clip(step(.35,.55,arm)*.5+step(.6,1.,arm)*.4,0,1)*(1-hands); v2=H.veins(s,f,.036,174,.05)*step(.9,1.1,arm)*step(1.7,1.3,arm)*(1-s.palm)*.5; vein=blur(s,np.maximum(v,v2),.0014)
    fh=F.HEADS['f0']; fold=WR.depth(o.a,WR.families(fh),o.u*np.where(s.ears>.3,0,1)*(1-.8*lips),s.p,noise)+.8*WR.depth(o.a,WR.neck(fh),f.front*step(250,300,o.y)*step(420,380,o.y)*(abs(s.p[:,0])<.09)*.55,s.p,noise,19); net,_=cells(s,.0036,8); pores=pores*1.3-.00008*step(.16,0,net)*(1-lips)*(1-hands)
    lcr=np.maximum(0,.5+.5*np.sin(s.p[:,0]*2*np.pi/.0032+2.2*noise(s.p,.009,71,2)))**3*step(.2,.7,.5+.5*noise(s.p,.007,72,2))*lips
    h=form-.00011*lcr+fine*.6+fold*WK+ear+lines+pores+lump+vein*.0016-.00012*lipc
    c=lambda *v:np.array(v,'f4'); skin,dark,pale=[c(*t) for t in TONE[n]]; tan=skin*.5+c(.62,.38,.24)*.5; mix=lambda C,t,k:C+(t-C)*np.clip(k,0,1)[:,None]
    cloud=.5+.5*noise(s.p,.06,5,4,.55); spot=.5+.5*noise(s.p,.010,6,3,.6); C=np.tile(skin,(N,1)); C=mix(C,dark,.10*step(.4,.95,cloud)+.07*step(.55,.95,spot)); C=mix(C,pale,.14*step(.4,.95,1-cloud))
    C=mix(C,dark,.15*np.clip(-grain,0,1)*gw); C=mix(C,pale,.09*np.clip(grain,0,1)*gw)
    b=broad/.004; C=mix(C,pale,.22*np.clip(b,0,1)); C=mix(C,dark,.40*np.clip(-b,0,1)+.34*np.clip(-(fine+ear*.6)/.0016,0,1)); nb=1-o.head; nk=1-.75*step(395,350,o.y)
    C=mix(C,dark,.30*np.clip(-fold/.0009,0,1)); C=mix(C,pale,.25*np.clip(fold/.0002,0,1)); 
    bf=blur(s,ex,.006)/.0055*nb*mus; C=mix(C,dark,.09*np.clip(-bf,0,1)); C=mix(C,pale,.10*np.clip(bf,0,1)); C=mix(C,pale,.13*f2_*hide_); C=mix(C,dark,.09*f1_*hide_); C=mix(C,pale,(.22*r1+.18*r2)*keep*hk); C=mix(C,dark,(.20*g1+.20*g2)*keep*hk)
    le=lambda T,r:np.exp(-(folds.seg(o.a,T)/r)**2)*o.u
    # the face: shade round the eyes and under the cheekbone, warmth on nose, cheeks and ears
    C=mix(C,dark*.8,.42*le([(26,193),(40,194),(54,190)],4.5)+.35*le([(18,176),(38,168),(60,174)],6)); C=mix(C,dark,.46*g(20,181,9,10)+.36*g(42,170,20,6)+.35*g(38,192,16,5)+.30*g(62,236,16,14)+.22*g(0,276,16,4)+.22*g(17,205,5,16)); C=mix(C,pale,.30*g(0,205,3.5,14)+.32*g(50,205,14,7)+.30*g(0,288,11,8)+.22*g(14,152,9,9)+.20*g(0,150,40,12)); C=mix(C,tan,.55*g(0,220,20,11)+.35*g(54,214,16,11)+.10*g(0,285,20,12))
    C=mix(C,pale,.42*g(18.5,217.5,3.2,4.5)+.25*g(0,213,6,7)); C=mix(C,dark,.30*g(14,208,3.5,3))
    if n in FRECK:
        fr,_=cells(s,.0040,33); on=step(.55,.75,.5+.5*noise(s.p,.006,34,2)); C=mix(C,c(.36,.16,.08),.75*FRECK[n]*step(.30,.52,fr)*on*np.clip(g(46,213,26,16)+.9*g(0,205,14,16),0,1))
    import nose; hw_=X; nos=np.exp(-np.abs(((hw_-11.8)+.4*(Y-223.6))/4.7)**2.2-np.abs((Y-(223.8+.035*(hw_-11)**2*.6))/2.5)**2.2)*near*np.clip(o.u*3+.5,0,1); C=mix(C,c(.045,.022,.014),.97*step(.25,.8,nos))
    er=s.ears*o.e; C=mix(C,tan,.55*er); C=mix(C,c(.17,.09,.045),.8*er*np.exp(-(folds.seg(o.b,[(268,578),(282,578)])/7)**2)); C=mix(C,tan*.55,.55*er*np.exp(-(folds.seg(o.b,[(285,555),(312,545),(336,531)])/7)**2))
    U,W=[(c(*t)*.60+skin*c(.92,.76,.78)*.40)*k_ for t,k_ in zip(LIPS[n],(1.0,1.02))]; C=mix(C,U,.92*lipu*(X<34.5)); C=mix(C,W,.90*lipl*(X<34.5)); C=mix(C,W*1.12,.3*lipl*g(9,264,12,4)); C=mix(C,U*.8,.30*lcr); C=mix(C,c(.07,.03,.022),.45*np.exp(-((Y-line)/.7)**2)*near*step(32.5,28,X)); C=mix(C,pale,.10*np.exp(-((Y-lt+2.4)/1.6)**2)*near*(X<20)); C=mix(C,c(.27,.12,.10),.85*s.lips*(1-lips)*(X<36)*np.exp(-((Y-line)/2.2)**4))
    # lids: a dark lash line, the lid's crease, brows
    C=mix(C,dark*.45,.62*le([(21,183),(28,176.5),(40,172.2),(52,175),(62,180)],2.2)); C=mix(C,c(.03,.022,.018),.97*np.clip(1.35*le([(20.5,187.),(24,183.6),(31,178.8),(39,176.6),(47,178.),(55,182),(61,179.5)],1.25),0,1)); C=mix(C,c(.16,.07,.045),.75*le([(21,189),(30,188.8),(41,188.2),(50,186.4),(56,184)],1.1))
    top=np.interp(X,[11,14,30,48,58,66],[167,167,160.5,153.5,157.5,164.5]); bot=np.interp(X,[11,14,30,40,50,60,66],[174,175,171,167,161,161.8,165.5]); gr=step(.15,.6,.5+.5*noise(np.c_[(X*.5-Y*.85)/1240,(X*.85+Y*.5)*.08/1240+np.sign(o.p[:,0]),o.p[:,1]*.02],.0012,61,2)); br=step(-1.2,1.4,Y-top)*step(1.2,-1.2,Y-bot)*step(10.5,16,X)*step(67,62,X)*o.u; br=br*(.62+.38*gr); C=mix(C,c(.050,.042,.036),.96*br*brows); h=h+br*gr*.0004*brows
    C=mix(C,tan,.75*s.palm+.7*s.sole+.45*s.knuckle+.25*step(1.25,1.9,arm)+.22*np.where(s.toes>0,s.toes,0)); C=mix(C,pale,.25*s.knuckle); nl=np.clip(np.maximum(s.fnail,s.tnail),0,1); C=mix(C,c(.55,.43,.33),.75*step(.4,.7,nl)); C=mix(C,dark*.8,.5*np.exp(-((nl-.35)/.14)**2)*(nl>.02)); P=np.c_[abs(s.p[:,0]),s.p[:,1:]]; j=s.joint
    for bn,r,k in(('lowerarm_l',.040,.40),('calf_l',.050,.50)): C=mix(C,pale*.5+tan*.5,k*np.exp(-((P-j[bn])**2).sum(1)/r**2/2)*(f.front if bn[0]=='c' else f.back)*(.55+.45*spot))
    C=mix(C,skin*c(.75,.88,.95),.25*vein); cav=np.clip((h-blur(s,h,.007))/.0018,-1,1); shade=1+.26*np.minimum(cav,0)+.10*np.maximum(cav,0)
    for pts,r in SCARS.get(n,()):
        m_=me or o; k_=F.Face(n).k; xy=np.c_[m_.p[:,0]*k_,m_.y]; w=np.clip((-m_.n[:,1]+.15)/.3,0,1)*(s.ears<.5); a=np.array(pts,float); d=folds.seg(xy+wp*.6,pts); k=np.exp(-(d/r)**2)*w; t=xy@(a[-1]-a[0])/np.linalg.norm(a[-1]-a[0]); bead=.5+.5*np.sin(t*1.5); C=mix(C,c(.50,.30,.25),.55*k); C=mix(C,c(.26,.09,.075),.75*np.exp(-(d/(r*.32))**2)*w); h=h+(.0007*k*(.5+.5*bead)-.0008*np.exp(-(d/(r*.4))**2)*w)
    if cover:
        bz,band,st,ruck=clothes(f); weave=.5+.5*noise(s.p,.0011,88,2); wr=noise(s.p*np.array([1,1,.45]),.03,89,3); C=mix(C,c(.33,.25,.215)*(.86+.22*weave+.10*wr+.16*ruck)[:,None],bz); shade=shade*(1-bz)+bz*(1-.42*st); h=h*(1-.75*bz)+bz*(.0028+.0010*band+.0003*weave+.0009*wr+.0014*ruck)
    else: bz=0*h
    lin=np.where(C<=.04045,C/12.92,((C+.055)/1.055)**2.4)*np.clip(shade,.4,1.3)[:,None]
    rough=np.clip(.57+.22*bz+.07*noise(s.p,.02,12,2)-.03*grain*gw-.02*lips-.09*g(0,218,12,16)-.06*g(50,205,16,9)-.05*g(0,150,40,16),.30,.85); return dict(lin=lin,h=h,rough=rough,C=C,shade=shade)
def write(n,P,d):
    import cv2; s=H.sheet(); f=H.Fig(s,P); o=O.Head(s,np.load('face_f0.npy'),'f0'); o.head=step(float(ref.fz(268)),float(ref.fz(252)),o.p[:,2]); r=make(s,f,o,n,me=O.Head(s,P,n)); os.makedirs(d,exist_ok=True); H.save(s,r['lin'],d+'/colour.png'); H.save(s,r['rough'],d+'/rough.png'); cv2.imwrite(d+'/normal.png',(H.normalmap(s,f,r['h'])[...,::-1]*255+.5).astype('u1'))
if __name__=='__main__':
    import time; t=time.time()
    for n in sys.argv[1:]: write(n,np.load(f'face_{n}.npy'),f'/tmp/tex_{n}'); print('sheet',n,round(time.time()-t))
