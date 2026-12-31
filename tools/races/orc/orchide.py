"the orc's hide: relief and colour by rule. Drawn on the first head and the body once; every head and tone wears the same sheet"
import sys,os,numpy as np,lab as L,ref,hide as H,folds,faces as F,solve as Q,skin as K
from hide import step,noise,cells,blur
TONE=dict(m0=((.47,.41,.205),(.225,.195,.075),(.68,.59,.42)),m1=((.36,.335,.225),(.14,.135,.07),(.50,.475,.36)),m2=((.45,.31,.205),(.23,.135,.07),(.64,.49,.38)),m3=((.285,.295,.295),(.105,.105,.10),(.47,.48,.49)))
# grooves and small ridges too fine for the body's own points: front (half width,row) and side (column,row) of the first head
FINE=[([(56,182),(74,190),(84,206)],2.4,-.4),([(0,221),(12,219),(22,222)],2.,-.8),([(4,226),(14,224)],1.6,-.4),([(10,229),(17,236)],1.6,-.4),
 ([(29,232),(38,255),(55,284),(64,297)],3.,-.8),([(38,232),(53,241),(66,262),(73,284)],2.4,-.6),([(34,228),(47,232),(60,227)],1.6,-1.),([(36,233),(50,237),(64,232)],1.4,-.6),([(64,224),(80,228)],1.4,-.7),([(64,221),(82,220)],1.4,-.7),([(64,227),(78,236)],1.4,-.6),([(62,217),(80,211)],1.4,-.5),
 ([(28,238),(32,247),(29,256)],1.8,-1.4),([(24,257),(14,259)],1.6,-.9),([(10,270),(16,286)],1.7,-.5),([(24,268),(30,284)],1.6,-.5),([(36,272),(44,290)],1.6,-.5),
 ([(0,318),(20,322),(40,331),(64,341)],2.6,-1.2),([(4,322),(14,334),(20,348)],1.6,-.5),([(0,350),(2,376)],2.2,-1.),([(12,348),(22,356)],1.6,-.6),([(20,342),(34,350)],1.6,-.5),([(34,362),(44,352)],1.6,-.5),([(8,362),(18,370)],1.6,-.6),([(90,312),(94,330),(84,346)],2.,-1.3),([(100,300),(104,330)],1.8,-.6)]
SIDE=[([(190,646),(206,658),(212,668)],1.7,-.8),([(200,640),(222,652)],1.6,-.5),([(196,672),(210,706),(226,728)],1.9,-1.),([(206,668),(226,696),(238,712)],1.7,-.7),([(186,702),(200,728)],1.7,-.6),([(182,632),(210,622)],1.5,-.6),([(182,636),(212,634)],1.5,-.6),([(262,700),(238,752),(206,800)],3.,-1.2),([(292,700),(262,770),(236,828)],2.6,-1.)]
EAR=[([(272,634),(276,621),(286,611),(301,602),(320,594),(338,588),(350,588)],2.6,-3.2),([(351,590),(341,606),(331,623),(322,637),(311,651),(300,661),(288,667)],2.,-1.6),([(276,640),(290,646)],7,-3.),([(269,643),(268,656)],4,-3.),([(290,618),(301,634),(299,650),(288,658),(272,663)],3,1.8),([(263,648),(264,652)],4,2.),([(264,671),(278,669),(290,663)],2.,-1.3),([(310,612),(322,608)],5,-.8)]
BROW=dict(m0=1.,m1=.35,m2=.85,m3=.4)
class Head:
    "each texel on the first head, for the places of its features"
    def __init__(o,s,P0,name='m0'):
        q,_=L.pose(P0,ref.turns(P0)); q=q[:L.S]; n=Q.normals(q); on=lambda v:np.einsum('tk,tk...->t...',s.share,v[s.corner]); o.p,o.n=on(q),on(n); f=F.Face(name); h=f.h; o.y=h['eye']-(o.p[:,2]-f.z0)*f.k; o.x=abs(o.p[:,0])*f.k; o.a=np.c_[o.x,o.y]; o.b=np.c_[(o.p[:,1]-f.y0)*f.k+h['root'],np.interp(o.y,f._f,f._s)]
        ear=s.ears>.5; o.u=np.clip((-o.n[:,1]-.05)/.3,0,1)*(o.p[:,1]<f.y(h['root']-6))*(~ear); o.v=np.clip((abs(o.n[:,0])-.3)/.3,0,1)*(~ear); o.e=ear*np.clip((np.sign(o.p[:,0])*o.n[:,0]*.7-o.n[:,1]*.7+.1)/.3,0,1); o.head=step(400,375,o.y)
def draw(xy,T,w,rk=1.,hk=.001):
    ok=np.nonzero(w>.01)[0]; m=np.zeros(len(w)); x=xy[ok]; o=np.zeros(len(ok))
    for t,r,h in T:
        a=np.array(t,float); r=r*rk; i=np.nonzero(((x>a.min(0)-3*r)&(x<a.max(0)+3*r)).all(1))[0]
        if len(i): o[i]+=np.exp(-(folds.seg(x[i],t)/r)**2)*h*hk
    m[ok]=o; return m*w
def swirl(p,seed,size=.013,gap=.0042):
    "lines that wander, circle and break off, as in old thick hide: 0..1, 1 in the groove"
    f=noise(p,size,seed,3)*size*1.6/gap+noise(p,size*3,seed+1,1)*size*1.3/gap; w=np.cos(f*2*np.pi)*.5+.5; keep=step(-.30,.30,noise(p,size*.6,seed+2,2)); return w**3*keep,(1-w)**3*keep
def leather(p,size=.0021,seed=440,run=1.5):
    "the fine grain of thick hide, all over and even: short ridges that bend, fork and stop. -1 in the groove .. 1 on the ridge"
    w=np.c_[noise(p,size*2.6,seed+1,1),noise(p,size*2.6,seed+2,1),noise(p,size*2.6,seed+3,1)]*size*.55; a=noise(p,.02,seed+4,1); q=p+w; k=np.where(a>0,1.,1./run)
    n=np.where(a>0,noise(q*np.array([1,1,1/run]),size,seed,1),noise(q*np.array([1/run,1,1]),size,seed+7,1)); m=noise(q,size*1.9,seed+9,1); return np.tanh(2.6*(n+.35*m))
def hide(p,k=1.,seed=540):
    "the engraved lines of thick hide: thin wavy grooves side by side, 2 to 3 mm apart, that run along one another, bend and fork. grooves and the ridges between, 0..1"
    q=p+np.c_[noise(p,.011,seed+1,2),noise(p,.011,seed+2,2),noise(p,.011,seed+3,2)]*.0042*k; a=.5+.5*np.tanh(5*noise(p,.030,seed+4,1)); l=lambda A,sd:noise(q@np.array(A).T,.0034*k,sd,1)
    n=l([[.30,.1,.25],[0,.6,0],[-.55,.1,.95]],seed)*a+l([[.32,.1,-.22],[0,.6,0],[.45,.1,1.0]],seed+5)*(1-a); n/=np.sqrt(a*a+(1-a)**2); return np.exp(-(n/.17)**2),np.clip(np.abs(n)/.45-.35,0,1)
def make(s,f,o,tone=TONE['m0'],scars=(),brows=1.,cover=True,me=None,mus=1.):
    N=len(s.p); face=np.clip(o.u+o.v,0,1)*o.head; q=o.p*np.array([1,1,1.])
    wp=np.c_[noise(s.p,.012,401,2),noise(s.p,.012,402,2)]*1.6; form,high=H.heights(s,f,face=False); form=form*(1-o.head)*mus   # the body's own muscles below the head
    fine=1.5*(draw(o.a+wp,FINE,o.u)+draw(o.b+wp,SIDE,o.v*(o.y<395),1.3,.0005)); ear=1.8*draw(o.b,EAR,o.e); broad=draw(o.a,sum(folds.FR.values(),[]),o.u)+draw(o.b,sum(folds.SD.values(),[]),o.v)
    arm,leg=s.arm,s.leg; g1,r1=swirl(s.p,410); g2,r2=swirl(s.p,420,.030,.0052); hands=np.maximum(s.palm,s.sole)
    brow_=1-.75*step(190,172,o.y)*(s.ears<.3)
    nk_=1-.62*step(380,410,o.y)*step(620,520,o.y)*(s.arm<.05); keep=nk_*np.clip(.8+.2*noise(s.p,.05,9),0,1)*(1-.8*hands)*(1-.75*s.lips)*(1-.55*(s.ears>.5)); lines=(-.00060*g1+.00034*r1)*keep*(1-.42*o.head*brow_)+(-.00060*g2+.00028*r2)*keep*(1-.40*o.head*brow_)
    f1_,f2_=hide(s.p,.72); hide_=o.head*np.clip(.72+.55*noise(s.p,.035,511,2),.25,1.15)*(1-.8*s.lips)*(1-.6*(s.ears>.5)); lines=lines+(-.00026*f1_+.00010*f2_)*hide_
    pore,_=cells(s,.0021,3); pores=-.00010*step(.3,0,pore); mid,_=cells(s,.0052,2); net=-.00022*step(.18,0,mid)*np.clip(.6*step(.2,1,arm)+.5*leg+.4*s.knuckle,0,1)
    v1=H.veins(s,f,.075,74,.075); v2=H.veins(s,f,.036,174,.05); where=np.clip(step(.25,.45,arm)*.8+step(.5,1.,arm)*.5+.45*step(.35,.8,leg)*(leg<1),0,1)*(1-hands); hd=step(.9,1.1,arm)*step(1.7,1.3,arm)*(1-s.palm); vein=blur(s,np.maximum(v1*where*step(-.4,.1,noise(s.p,.12,5)),v2*hd*.8),.0012)
    import wrinkles as WR; fh=F.HEADS['m0']; fold=WR.depth(o.a,WR.families(fh,True),o.u*np.where(s.ears>.3,0,1)*(1-.8*s.lips)*o.head,s.p,noise)+WR.depth(o.a,WR.neck(fh),f.front*step(fh['eye']+60,fh['eye']+110,o.y)*step(fh['eye']+260,fh['eye']+200,o.y)*(abs(s.p[:,0])<.11)*.55,s.p,noise,19)
    lipc=s.lips*step(.35,.85,noise(np.c_[s.p[:,0],s.p[:,1]*.1,s.p[:,2]*.1],.0026,66,2))
    lcr=np.maximum(0,.5+.5*np.sin(s.p[:,0]*2*np.pi/.0040+2.6*noise(s.p,.010,71,2)))**3*step(.15,.6,.5+.5*noise(s.p,.008,72,2))*s.lips; mz=np.exp(-((o.a[:,0]/62)**4+((o.a[:,1]-278)/22)**4))*o.u; ch_=np.exp(-((o.a[:,0]/75)**4+((o.a[:,1]-352)/26)**4))*o.u; m1,m2=swirl(s.p*np.array([1,1,.62]),430,.011,.0031); lines=lines+(-.00042*m1+.00024*m2)*np.clip(mz+.7*ch_,0,1)*(1-s.lips)
    grain=leather(s.p); gw=np.clip(.80+.35*noise(s.p,.045,451,2),.35,1.2)*(1-s.lips)*(1-.6*(s.ears>.5))*(1-.8*hands); lump=.00030*noise(s.p,.012,4,3)*(1-.6*s.lips)+.00017*grain*gw; h=form+fine*.8+fold*1.4+ear+lines+pores+net+vein*.0026+lump-.00055*lcr-.0002*lipc
    c=lambda *v:np.array(v,'f4'); skin,dark,pale=[c(*t) for t in tone]; tan=skin*.55+c(.62,.40,.25)*.45; mix=lambda C,t,k:C+(t-C)*np.clip(k,0,1)[:,None]
    cloud=.5+.5*noise(s.p,.06,5,4,.55); spot=.5+.5*noise(s.p,.010,6,3,.6); C=np.tile(skin,(N,1)); C=mix(C,dark,.22*step(.4,.95,cloud)+.16*step(.55,.95,spot)); C=mix(C,pale,.16*step(.4,.95,1-cloud))
    # where flesh stands proud the hide is worn pale, in the folds it is dark: from the drawn forms, never from the mesh
    b=broad/.004; C=mix(C,dark,.55*np.clip(-fold/.0010,0,1)); C=mix(C,pale,.25*np.clip(fold/.0003,0,1)); C=mix(C,pale,.30*np.clip(b,0,1)); C=mix(C,dark,.42*np.clip(-b,0,1)+.32*np.clip(-(fine+ear*.6)/.0018,0,1))
    C=mix(C,dark,.72*np.clip(-f.curv2/.006,0,1)*(1-o.head)*mus+.45*np.clip(-f.curv/.0016,0,1)*(1-o.head)*mus); C=mix(C,pale,.10*np.clip(f.curv2/.007,0,1)*(1-o.head)); C=mix(C,skin*1.3+.02,(.30*np.clip(f.curv2/.007,0,1)+.22*step(.002,.010,blur(s,high,.003)-blur(s,high,.016)))*(1-o.head))
    bf=f.form/.0055*(1-o.head)*mus; C=mix(C,dark,.46*np.clip(-bf,0,1)); C=mix(C,skin*1.32+.02,.42*np.clip(bf,0,1))
    C=mix(C,pale,(.24*r1+.16*r2)*keep*(1-.62*o.head*brow_)); C=mix(C,dark,(.24*g1+.20*g2)*keep*(1-.62*o.head*brow_))
    C=mix(C,pale,.15*f2_*hide_); C=mix(C,dark,.17*f1_*hide_)
    C=mix(C,dark,.17*np.clip(-grain,0,1)*gw); C=mix(C,pale,.13*np.clip(grain,0,1)*gw)
    X,Y=o.a.T; g=lambda x,y,rx,ry:np.exp(-((X-x)/rx)**2-((Y-y)/ry)**2)*o.u
    C=mix(C,dark,.80*g(44,222,30,9)+.45*g(24,222,12,9)+.35*g(62,336,34,12)+.25*g(0,317,34,7)); C=mix(C,dark*.55,.55*g(46,220,20,6)); C=mix(C,pale,.45*g(0,240,9,9)+.30*g(0,342,20,12)+.22*g(26,196,12,12)+.22*g(84,239,18,9))
    C=mix(C,tan,.30*g(26,248,10,10)+.18*g(0,250,20,10)); under=step(-.2,-.7,o.n[:,2])*step(5,9,X)*step(29,23,X)*(Y>240)*(Y<258)*(o.u+.6*(o.p[:,1]<F.Face('m0').y(140))); C=mix(C,c(.05,.028,.016),.96*under)
    er=s.ears*o.e; C=mix(C,tan*.80,.45*er); con=np.exp(-(folds.seg(o.b,[(270,646),(284,636)])/8)**2)*er; C=mix(C,c(.15,.085,.045),.85*con)
    low=step(-.0006,.0006,.7505-s.p[:,2]); up=np.interp(X,[0,14,25,40,60,84],[289,285,288,296,306,314]); upm=step(-1.5,1.5,Y-up); lipin=s.lips*step(-.138,-.146,s.p[:,1]); ls=blur(s,s.lips.astype('f4'),.0014); C=mix(C,skin*.30+c(.50,.33,.245)*.70*skin.mean()/.345,.78*ls*low); C=mix(C,dark*.8,.55*lcr*low); C=mix(C,dark*c(1.0,.72,.62),.80*ls*(1-low)*upm); C=mix(C,c(.10,.05,.035),.9*s.lips*(1-step(-.135,-.144,s.p[:,1]))*(X<70)*upm)
    C=mix(C,tan,.75*s.palm+.7*s.sole+.45*s.knuckle+.30*step(1.25,1.9,arm)+.45*np.where(s.toes>0,s.toes,0)); C=mix(C,pale,.35*s.knuckle)
    P=np.c_[abs(s.p[:,0]),s.p[:,1:]]; j=s.joint
    for bn,r,k in(('lowerarm_l',.045,.45),('calf_l',.055,.55)): C=mix(C,pale*.5+tan*.5,k*np.exp(-((P-j[bn])**2).sum(1)/r**2/2)*(f.front if bn[0]=='c' else f.back)*(.55+.45*spot))
    C=mix(C,skin*c(.72,.85,.95),.35*vein); nip=step(13,8,np.where(f.front>.1,np.hypot(f.F[:,0]-92,(f.F[:,1]-374)*1.2),99))*(arm<.02)*(1-o.head); C=mix(C,c(.24,.15,.12),.75*nip)
    cav=np.clip((h-blur(s,h,.007))/.0018,-1,1); shade=1+.30*np.minimum(cav,0)+.12*np.maximum(cav,0)
    for pts,r,view in scars:   # a cut that healed badly
        m_=me or o; xy=np.c_[m_.p[:,0]*F.K,m_.y] if view=='f' else m_.b; w=np.clip((-m_.n[:,1]+.15)/.3,0,1)*(s.ears<.5)*(m_.y<300) if view=='f' else np.clip(np.sign(m_.p[:,0])*m_.n[:,0]*2,0,1)*(m_.p[:,0]>0)*(s.ears<.5); a=np.array(pts,float); d=folds.seg(xy+wp*.5,pts); k=np.exp(-(d/r)**2)*w; t=(xy@(a[-1]-a[0])/np.linalg.norm(a[-1]-a[0])); bead=.5+.5*np.sin(t*1.25); C=mix(C,c(.50,.31,.25),.55*k*(.6+.4*bead)); C=mix(C,c(.24,.08,.065),.75*np.exp(-(d/(r*.28))**2)*w); h=h+(.0010*k*(.5+.5*bead)-.0012*np.exp(-(d/(r*.4))**2)*w); C=mix(C,pale*c(1.1,1,1),.4*k*bead)
    bt=np.interp(X,[36,55,70,86],[208,196,194,203]); bb=np.interp(X,[36,55,70,86],[213,210,207,208]); ax=abs(o.p[:,0]); gr=step(.15,.6,.5+.5*noise(np.c_[(ax*.45-o.p[:,2]*.9),(ax*.9+o.p[:,2]*.45)*.10+np.sign(o.p[:,0]),o.p[:,1]*.02],.0017,61,2)); br=step(-2,3,Y-bt)*step(1.5,-1.5,Y-bb)*step(34,52,X)*step(90,78,X)*o.u*(.45+.55*gr); C=mix(C,c(.07,.06,.05),.92*br*brows); h=h+br*gr*.0004*brows
    if cover:
        bz,edge=H.briefs(f); weave=.5+.5*noise(s.p,.0011,88,2); wr=noise(s.p*np.array([1,1,.45]),.03,89,3); C=mix(C,c(.345,.255,.215)*(.86+.22*weave+.10*wr)[:,None],bz); shade=shade*(1-bz)+bz*(1-.45*edge[1]); h=h*(1-.75*bz)+bz*(.0028+.0010*edge[0]+.0003*weave+.0009*wr)
    else: bz=0*h
    lin=np.where(C<=.04045,C/12.92,((C+.055)/1.055)**2.4)*np.clip(shade,.4,1.3)[:,None]
    rough=np.clip(.60+.20*bz+.08*noise(s.p,.02,12,2)-.05*grain*gw-.10*s.lips-.07*g(0,240,18,16)-.03*g(0,170,50,20),.36,.85); return dict(lin=lin,h=h,rough=rough,C=C,shade=shade)
SCARS=dict(m1=[([(-61,95),(-47,137),(-29,180)],2.6,'f')],m2=[([(60,137),(38,165),(27,192)],1.8,'f'),([(1048,682),(1062,697),(1086,722)],1.8,'s')])
def write(n,P,d,s=None,mus=1.):
    import cv2; s=s or H.sheet(); f=H.Fig(s,P); o=Head(s,np.load('bare_m0.npy')); r=make(s,f,o,TONE[n],SCARS.get(n,()),brows=BROW.get(n,1.),me=Head(s,P,n),mus=mus); os.makedirs(d,exist_ok=True); H.save(s,r['lin'],d+'/colour.png'); H.save(s,r['rough'],d+'/rough.png'); cv2.imwrite(d+'/normal.png',(H.normalmap(s,f,r['h'])[...,::-1]*255+.5).astype('u1')); return s,f,o
if __name__=='__main__':
    import time; t=time.time(); n=sys.argv[1]; write(n,np.load(f'face_{n}.npy'),f'/tmp/tex_{n}'); print('sheet',round(time.time()-t))
