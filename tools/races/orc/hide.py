import sys,os,pickle,numpy as np,lab as L,ref,relief as RL,solve as Q
sys.path.insert(0,'/home/user/rim3d/tools/races'); sys.path.insert(0,'/home/user/rim3d/tools/makehuman')
import skin as K, mh_muscles as MU, mh_muscle_map as MM
S=L.S; step,bump=K.step,K.bump; import hashlib
os.makedirs('/tmp/hc',exist_ok=True)
def kept(key,fn):
    f='/tmp/hc/'+hashlib.md5(repr(key).encode()).hexdigest()+'.npy'
    if os.path.exists(f): return np.load(f,allow_pickle=True)
    v=np.asarray(fn()); np.save(f,v.astype('f4') if v.dtype.kind=='f' else v); return np.load(f)
def noise(p,*a,**k): return kept(('n',float(p[::9973].sum()),len(p),a,tuple(k.items())),lambda:K.noise(p,*a,**k))
def cells(s,*a): return kept(('c',len(s.p),a),lambda:np.stack(K.Sheet.cells(s,*a)))
def sheet(size=2048):
    f=f'/tmp/sheet{size}.pkl'
    if os.path.exists(f): return pickle.load(open(f,'rb'))
    s=K.Sheet(L.H,size); s.human=None; pickle.dump(s,open(f,'wb')); return s
class Fig:
    "each texel on the race's own body, standing as in the pictures"
    def __init__(f,s,P):
        q,A=L.pose(P,ref.turns(P)); q=q[:S]; n=Q.normals(q); f.s=s
        on=lambda v:np.einsum('tk,tk...->t...',s.share,v[s.corner])
        f.p=on(q).astype('f4'); f.n=on(n); f.n/=np.linalg.norm(f.n,axis=1,keepdims=True)+1e-9
        c=(L.H.smooth(q,4)-q); f.curv=on(L.H.smooth(-(c*n).sum(1),1)); c=(L.H.smooth(q,25)-q); f.curv2=on(L.H.smooth(-(c*n).sum(1),2))   # how far it stands out of its surroundings, metres
        f.F=np.c_[abs(f.p[:,0])*ref.SF,Q.to_px(f.p,'front')[:,1]]; f.B=np.c_[abs(f.p[:,0])*ref.SS,Q.to_px(f.p,'back')[:,1]]
        f.S=Q.to_px(f.p,'side'); f.face=np.c_[f.F[:,0]*4,f.F[:,1]*4]; f.sidef=np.c_[(f.S[:,0]-90)*4.318,f.S[:,1]*4.32]
        f.front=np.clip((-f.n[:,1]-.02)/.35,0,1); f.back=np.clip((f.n[:,1]-.05)/.35,0,1); f.on=on
    def lines(f,T,xy,fr,k=1.,rmin=0):
        m=np.zeros(len(f.p),'f4'); ok=fr>.01; xy=xy[ok]; o=np.zeros(ok.sum(),'f4')
        lo,hi=[np.array(v) for v in ((-1e9,-1e9),(1e9,1e9))]
        for pts,r,h in T:
            r=max(r,rmin); a=np.array(pts,float); i=np.nonzero(((xy>a.min(0)-3*r)&(xy<a.max(0)+3*r)).all(1))[0]
            if len(i): o[i]+=np.exp(-(RL.seg(xy[i],pts)/r)**2)*h*k
        m[ok]=o; return m*fr
def blur(s,v,metres,texel=None):
    im=np.zeros((s.size,s.size)); im[s.have]=v; r=max(1,int(metres/s.texel)); return MM.blur(im,s.have,r)[s.have]
def texel(s):
    im=np.full((s.size,s.size,3),np.nan); im[s.have]=s.p; d=np.linalg.norm(im[:,1:]-im[:,:-1],axis=2); s.texel=float(np.nanmedian(d)); return s.texel
def normalmap(s,f,h):
    "h metres per texel; Unreal's green down"
    n=s.size; im=np.zeros((n,n)); im[s.have]=h; P=np.zeros((n,n,3)); P[s.have]=f.p; o=[]
    for ax in(1,0):
        a=np.roll(im,-1,ax)-np.roll(im,1,ax); d=np.linalg.norm(np.roll(P,-1,ax)-np.roll(P,1,ax),axis=2); ok=s.have&np.roll(s.have,-1,ax)&np.roll(s.have,1,ax)&(d<12*s.texel)&(d>1e-7); o.append(np.where(ok,a/np.where(ok,d,1),0))
    x,y=-o[0],-o[1]; k=np.sqrt(x*x+y*y+1); return np.stack([x/k,y/k,1/k],-1)*.5+.5
# more strokes: ones that are only drawn (too fine for the body's points)
FACE=RL.STROKES+[([(8,330),(70,318),(130,325)],5,-1.2),([(6,300),(80,290),(120,298)],5,-1.0),([(18,405),(30,470)],5,-2.2),([(52,415),(40,455)],5,-1.2),
 ([(150,505),(215,480)],5,-1.),([(155,515),(225,510)],5,-1.),([(150,525),(215,540)],5,-1.),([(85,545),(125,556),(165,545)],5,-1.4),([(90,562),(130,575),(170,560)],5,-1.),
 ([(20,515),(28,545)],5,-1.),([(0,500),(35,505)],4,-1.2),([(0,488),(30,492)],4,-1.),([(180,600),(210,690)],7,-1.2),([(30,762),(45,800)],7,-1.),([(0,770),(0,800)],8,-1.2),([(175,700),(190,760)],7,-1.3)]
def heights(s,f,fine=True,face=True):
    fig=MU.Figure.load(MM.MUSCLES); spot=np.einsum('tk,tkj->tj',s.share,fig.p[s.corner]); high,al,across,block=kept(('m',len(s.p)),lambda:np.stack(MU.relief(fig,spot,fibres=True))); texel(s)
    head=s.on_head; neck=step(.58,.50,s.p[:,2]*0+f.p[:,2])
    lane=across/np.maximum(.35+.65*np.sin(np.pi*np.clip(al,.05,.95)),.3)/.0062; fibre=np.sin(lane*6.283+2.1*np.sin(al*9+lane*.37))*(.6+.4*np.sin(lane*1.7+al*5))*(1-block)
    torso=(s.arm<.02)&(s.leg==0)&(head<.5)
    lo=blur(s,high,.022); hp=np.clip(blur(s,high,.0045)-lo,-.008,.007); hp=np.where(hp<0,-.0052*np.tanh(-hp/.0052),hp); belly=(ref.SEX=='m')*f.front*step(150,120,f.F[:,0])*step(365,385,f.F[:,1])*step(600,570,f.F[:,1])*torso; hp*=1-belly; m=(1 if ref.SEX=='m' else np.where(s.on_arm>.3,1.3,.22))*hp*np.where(torso,.9,.30)*(1-head)*(1-.6*step(.42,.50,f.p[:,2]))
    bare=(abs(f.p[:,0])<.045)&(f.F[:,1]>560)&(f.F[:,1]<720); 
    m+=(1 if ref.SEX=='m' else .25)*fibre*.00034*np.clip(high/.012,0,1)*(1-head)
    wp=np.c_[noise(s.p,.05,301,2),noise(s.p,.05,302,2)]*(7 if ref.SEX=='m' else 2.5); fr=f.front*(1-s.on_arm)*(1-head)
    up=lambda T,g=1.9:[(p,r,h*(g if h>0 else 1.)) for p,r,h in T]
    arms=(s.on_arm>.3)*(1-head)*step(1.0,.8,s.arm)
    form=f.lines(up(RL.FRONT),f.F+wp,fr*(1-(.45 if ref.SEX=='m' else 0)*step(640,690,f.F[:,1])),.00085,rmin=8)+f.lines(up(RL.BACK),f.B+wp*.8,f.back*(1-s.on_arm)*(1-head),.0005,rmin=8)+f.lines(up(RL.ARMS,1.4),f.F+wp,f.front*(f.F[:,1]>300)*(s.on_arm>.05)*(1-head),.0008,rmin=6)+f.lines(up(RL.ARMB,1.4),f.B+wp*.8,f.back*(s.on_arm>.05)*(1-head),.0006,rmin=7)
    f.form=form; m+=form
    if face: m+=f.lines(FACE,f.face,f.front*(f.F[:,1]<230)*(s.ears<.5),.0009)*np.where(1,1,1)
    return m,high
def veins(s,f,cell,seed,w=.045):
    p=s.p*np.array([1,1,.62]); q=p+.008*np.c_[noise(p,.03,seed+1),noise(p,.03,seed+2),noise(p,.03,seed+3)]; v=abs(noise(q,cell,seed,1)); return step(w,0,v)
def orc(s,f,var=0):
    form,high=heights(s,f); N=len(s.p); head,arm,leg=s.on_head,s.arm,s.leg
    # veins
    v1=veins(s,f,.075,74,.075); v2=veins(s,f,.036,174,.05)
    where=np.clip(step(.25,.45,arm)*.8+step(.5,1.,arm)*.5+.45*step(.35,.8,leg)*(leg<1),0,1)*(1-s.palm)*(1-s.sole); hands=step(.9,1.1,arm)*step(1.7,1.3,arm)*(1-s.palm)
    vein=blur(s,np.maximum(v1*where*step(-.4,.1,noise(s.p,.12,5)),v2*hands*.8),.0012)
    # the hide: creases in two sizes, crossing lines, pores
    big,own=cells(s,.0105,1); mid,_=cells(s,.0052,2); fine,_=cells(s,.0021,3)
    cr=np.clip(.30+.45*step(.0,.8,arm)+.4*f.back+.3*leg+.5*s.knuckle,0,1)*(1-.55*head)*(1-.7*s.lips)
    crease=-.00050*step(.16,0,big+.10*noise(s.p,.004,8))*cr*step(-.35,.35,noise(s.p,.05,9))-.00034*step(.2,0,mid)*(.4+.6*cr)-.00013*step(.3,0,fine)
    palmc=0
    lump=.00035*noise(s.p,.012,4,3)*(1-.6*s.lips)
    h=form+vein*.0026+crease+lump
    # colours, sRGB
    c=lambda r,g,b:np.array([r,g,b],'f4')
    skin,dark,pale,tan,lip=c(.49,.43,.155),c(.29,.27,.085),c(.62,.555,.33),c(.57,.41,.24),c(.46,.345,.225)
    C=np.tile(skin,(N,1)); mix=lambda C,t,k:C+(t-C)*np.clip(k,0,1)[:,None]
    cloud=.5+.5*noise(s.p,.055,5,4,.6); spots=.5+.5*noise(s.p,.012,6,3,.6)
    out=np.sign(s.p[:,0])*s.n[:,0]
    C=mix(C,dark,  .24*step(.35,.95,cloud)+.20*step(.55,.9,spots))
    C=mix(C,pale,.20*step(.35,.95,1-cloud)*(.5+.5*spots)+.22*step(.0,.012,high)*step(.002,.010,blur(s,h,.003)-blur(s,h,.016)))
    C=mix(C,pale,.55*np.clip(f.curv/.0016,0,1)*np.where(head>.4,1,.6)+.30*np.clip(f.curv2/.006,0,1)); C=mix(C,dark,.70*np.clip(-f.curv/.0014,0,1)*np.where(head>.4,1,.7)+.40*np.clip(-f.curv2/.006,0,1))
    # face: shadow colour in sockets, folds and muzzle; tan on nose, brow and chin
    X,Y=f.face.T; on=f.front*(f.F[:,1]<225)*(s.ears<.5); g=lambda x,y,rx,ry:np.exp(-((X-x)/rx)**2-((Y-y)/ry)**2)*on
    C=mix(C,dark,.75*g(82,492,70,30)+.55*g(110,625,34,70)+.45*g(0,715,130,18)+.4*g(190,640,36,80)+.35*g(60,372,120,14))
    C=mix(C,pale,.38*g(0,560,34,26)+.35*g(0,790,60,34)+.3*g(150,440,60,16)+.28*g(175,560,40,22)+.25*g(60,340,80,30))
    C=mix(C,tan,.35*g(30,585,45,20)+.25*g(95,540,40,14))
    ear=s.ears; ny=blur(s,f.n[:,1],.004); inn=ear*step(.0,.65,-ny+.12*noise(s.p,.012,3,3)); C=mix(C,tan,.72*inn*(.75+.25*spots)+.15*ear); con=np.exp(-((X-212)/26)**2-((Y-520)/46)**2)*ear*f.front; C=mix(C,c(.17,.09,.04),.8*con)
    under=step(-.25,-.75,f.n[:,2])*step(8,14,X)*step(52,40,X)*(Y>556)*(Y<612)*on**.2; C=mix(C,c(.07,.04,.025),.95*under)
    low=step(-.0006,.0006,.7505-s.p[:,2]); red=s.lips*step(.150,.156,-s.p[:,1]+0*s.x+.35*s.x); C=mix(C,c(.60,.43,.32),.80*s.lips*low); C=mix(C,c(.24,.13,.075),.75*s.lips*(1-low)*step(.757,.752,s.p[:,2])); C=mix(C,c(.33,.19,.12),.5*s.lips*low*step(.35,.8,noise(np.c_[s.p[:,0]*1.,s.p[:,1]*.1,s.p[:,2]*.1],.0028,66,2)))
    C=mix(C,tan,.75*s.palm+.7*s.sole+.45*s.knuckle+.35*step(1.25,1.9,arm)+.45*np.where(s.toes>0,s.toes,0))
    P=np.c_[abs(s.p[:,0]),s.p[:,1:]]; j=s.joint
    for b,r,k in(('lowerarm_l',.045,.45),('calf_l',.055,.55)): C=mix(C,tan,k*np.exp(-((P-j[b])**2).sum(1)/r**2/2)*(f.front if b[0]=='c' else f.back)*(.55+.45*spots))
    # nipples, vein green, creases dark
    nx=np.hypot(f.F[:,0]-92,f.F[:,1]-374)*f.front**.2; C=mix(C,c(.33,.235,.165),.85*step(13,8,np.where(f.front>.1,np.hypot(f.F[:,0]-92,(f.F[:,1]-374)*1.2),99))*(s.arm<.02))
    C=mix(C,c(.33,.37,.17),.35*vein)
    cav=np.clip((h-blur(s,h,.009))/.0022,-1,1); cav2=np.clip((crease)/.0008,-1,0)
    shade=1+np.where(head>.5,.42,.26)*np.minimum(cav,0)+.10*np.maximum(cav,0)+.32*cav2
    # stubble of the shaved sides and the brows
    sx,sy=f.sidef.T; crown=stubble(s,f); gr=step(.35,.75,.5+.5*noise(s.p*np.array([1,.5,1.6]),.0022,60,2)); C=mix(C,c(.075,.07,.055),crown*(.60+.22*gr))
    b=brow(f)*on; gr=step(.25,.7,.5+.5*noise(np.c_[f.p[:,0]*1.+f.p[:,2]*.8,f.p[:,1]*.3,f.p[:,2]*1.8],.0021,61,2)); C=mix(C,c(.06,.055,.045),b*(.55+.35*gr)); h=h+b*gr*.0004
    bz,edge=briefs(f); weave=.5+.5*noise(s.p,.0011,88,2); wr=noise(s.p*np.array([1,1,.45]),.03,89,3); C=mix(C*1,c(.345,.255,.215)*(.86+.22*weave+.10*wr)[:,None],bz); shade=shade*(1-bz)+bz*(1-.45*edge[1]); h=h*(1-.75*bz)+bz*(.0028+.0010*edge[0]+.0003*weave+.0009*wr)
    lin=np.where(C<=.04045,C/12.92,((C+.055)/1.055)**2.4)*np.clip(shade,.3,1.3)[:,None]
    rough=np.clip(.57+.25*bz+.10*noise(s.p,.02,12,2)-.08*cr+.1*crown-.12*s.lips-.07*g(0,560,60,50)-.05*g(0,350,150,60),.3,.8)
    return dict(lin=lin,h=h,rough=rough,vein=vein,cav=cav)
def briefs(f):
    x=abs(f.p[:,0]); z=f.p[:,2]; k=step(-.08,.07,f.p[:,1]); X=x*ref.SF; Xb=x*ref.SS
    top=(1-k)*(ref.fz(np.interp(X,[0,60,110,150],[604,598,585,570])))+k*ref.sz(np.interp(Xb,[0,60,114],[452,450,446]))
    leg=(1-k)*ref.fz(np.interp(X,[0,22,50,100,150],[700,694,664,624,594]))+k*ref.sz(np.interp(Xb,[0,30,65,95,120],[566,563,549,516,484]))
    d=np.minimum(top-z,z-leg); d=np.where(f.s.arm>.02,-1,d); on=step(-.0006,.0006,d); band=step(.0,.002,d)*step(.017,.0155,top-z)+step(0,.002,d)*step(.0115,.010,z-leg); st=np.exp(-((top-z-.0165)/.0009)**2)+np.exp(-((z-leg-.011)/.0009)**2)+np.exp(-(d/.0012)**2); return on,(np.clip(band,0,1),np.clip(st,0,1))
def brow(f):
    X,Y=f.face.T; top=np.interp(X,[25,45,100,175,205],[470,452,440,440,452]); bot=np.interp(X,[25,45,100,175,205],[488,486,482,474,466]); return step(-6,8,Y-top)*step(6,-6,Y-bot)*(.25*step(22,45,X)+.75*step(55,105,X))*step(185,150,X)
def scalpline(f):
    "0 bare skin, 1 inside the strip where the long hair grows (picture: a strip over the crown, shaved below it)"
    x=abs(f.p[:,0]); X,Y=f.sidef.T
    strip=np.interp(X,[170,230,330,391,545,600,640,665],[352,350,336,326,332,405,500,570])
    return step(8,-14,Y-strip+16*noise(f.s.p,.007,77,2))
def stubble(s,f):
    X,Y=f.sidef.T; a=scalpline(f)*.9
    low=np.interp(X,[330,350,385,420,480,560,640],[330,400,455,430,545,570,600]); side=step(18,-30,Y-low)*step(355,400,X)
    top=(Y<340)*step(225,250,X+np.clip(60-f.face[:,0],0,60)*.0)
    return np.clip(np.maximum(a,.62*side),0,1)*(s.ears<.3)*(f.F[:,1]<200)*(s.arm<.02)
def save(s,v,path):
    import cv2; im=np.clip(s.paint(np.asarray(v,'f4').reshape(len(s.p),-1)),0,1); im=np.where(im<=.0031308,im*12.92,1.055*im**(1/2.4)-.055) if im.shape[2]==3 else im
    cv2.imwrite(path,(im[...,::-1]*255+.5).astype('u1'))
if __name__=='__main__':
    import cv2,time; t=time.time(); s=sheet(); P=np.load(sys.argv[1] if len(sys.argv)>1 else 'orc1.npy'); f=Fig(s,P); o=orc(s,f); os.makedirs('/tmp/tex',exist_ok=True)
    save(s,o['lin'],'/tmp/tex/colour.png'); save(s,o['rough'],'/tmp/tex/rough.png'); n=normalmap(s,f,o['h']); i=K.np; cv2.imwrite('/tmp/tex/normal.png',(n[...,::-1]*255+.5).astype('u1')); print('sheet',time.time()-t,s.texel)
