# Shared KD_* materials: photo scans blended, 2048 px. BaseColor / Normal (OpenGL) / ORM
import numpy as np,glob,sys,math,os
from PIL import Image,ImageFilter
L=os.environ.get('SCANS','/home/user/astra/texlib'); O='textures/'; N=2048
def im(p,g=False):
    a=Image.open(p); 
    if a.mode in('I;16','I'): a=Image.fromarray((np.asarray(a).astype('f')/257).astype('u1'))
    return np.asarray(a.convert('L' if g else 'RGB').resize((N,N),3)).astype('f')/255
def scan(n):
    f=glob.glob(f'{L}/{n}/*')
    def k(*w):
        for x in w:
            h=[p for p in f if x in p.rsplit('/',1)[1]]
            if h: return h[0]
    c=im(k('_Diffuse','_Color')); nn=im(k('_nor_gl','_NormalGL')); r=im(k('_Rough','_Roughness'),1)
    d=k('_Displacement','_disp'); h=im(d,1) if d else c.mean(2); a=k('_AO','_AmbientOcclusion'); a=im(a,1) if a else np.ones((N,N),'f')
    return dict(c=c,n=nn*2-1,r=r,h=h,a=a)
_f=np.fft.rfftfreq(N)[None,:]**2+np.fft.fftfreq(N)[:,None]**2
def blur(a,s): return np.fft.irfft2(np.fft.rfft2(a)*np.exp(-2*np.pi**2*s*s*_f),(N,N)).astype('f')
def nz(a): lo,hi=np.percentile(a,[2,98]); return np.clip((a-lo)/(hi-lo+1e-6),0,1)
rng=np.random.default_rng(7)
def noise(s): return nz(blur(rng.random((N,N)).astype('f'),s))
def grade(c,t,keep=.55,con=1.):          # move mean colour to t (sRGB 0-1), keep some of the scan's own hue
    l=c.mean(2,keepdims=True); m=c.reshape(-1,3).mean(0); g=(c-m)*keep+(l-l.mean())*(1-keep); return np.clip(np.array(t)+g*con,0.01,1)
def ss(a,b,x): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
def mix(a,b,m): return a*(1-m[...,None])+b*m[...,None] if a.ndim==3 else a*(1-m)+b*m
def fromh(h,s):
    gx=(np.roll(h,-1,1)-np.roll(h,1,1))*s; gy=(np.roll(h,-1,0)-np.roll(h,1,0))*s
    return np.dstack([-gx,gy,np.ones_like(h)])
def out(name,c,n,r,m=0.,a=None,s=1.):
    n=n.copy(); n[...,:2]*=s; n/=np.linalg.norm(n,axis=2,keepdims=True)
    # owner's rule 12-30: no flat gloss, no bumps too weak to see (limits: tools/surf_check.py)
    lum=c.mean(2); d=lum-blur(lum,24); d/=d.std()+1e-6; src=1.0*(noise(45)-.5)/.22+.7*(noise(160)-.5)/.22+.6*(noise(6)-.5)/.22-.7*np.clip(d,-2.5,2.5); src/=src.std(); want=.085; have=float(np.std(r))
    if have<want: r=np.clip(r+src*math.sqrt(want*want-have*have)*(.75 if r.mean()<.3 else 1),.06,.97)
    sl=float(np.hypot(n[...,0],n[...,1]).mean()); low=.05 if name in('Marble','MarbleRed','Lacquer','Cherry') else .11
    if sl<low: n=n+fromh(np.clip(d,-2.5,2.5)*.5+blur(noise(2.2),.6)*1.2,1.)*[1,1,0]*max(0.,low-sl)*2.2; n/=np.linalg.norm(n,axis=2,keepdims=True)
    a=np.ones((N,N),'f') if a is None else a; m=np.full((N,N),m,'f') if np.isscalar(m) else m
    for k,x in(('BaseColor',c),('Normal',n*.5+.5),('ORM',np.dstack([a,np.clip(r,.04,1),m]))): Image.fromarray((np.clip(x,0,1)*255+.5).astype('u1')).save(f'{O}.tmp_{name}_{k}.jpg',quality=94,subsampling=0); os.replace(f'{O}.tmp_{name}_{k}.jpg',f'{O}T_KD_{name}_{k}.jpg')
    print(name,c.reshape(-1,3).mean(0).round(2),'rough',r.mean().round(2),'bump',np.abs(n[...,:2]).mean().round(3))
def stone(name,a,b,t1,t2,s=1.6,pit=None):
    A,B=scan(a),scan(b); m=ss(.42,.62,noise(110)*.7+nz(B['h'])*.3); c=mix(grade(A['c'],t1,.35),grade(B['c'],t2,.35),m); n=mix(A['n'],B['n'],m); r=mix(A['r'],B['r'],m)
    if pit: P=scan(pit); q=ss(.35,.12,nz(P['c'].mean(2)))*ss(.4,.7,noise(60)); c=c*(1-.45*q[...,None]); n=n+P['n']*np.array([.8,.8,0])
    c=c*(.93+.14*noise(200))[...,None]; out(name,c,n,np.clip(r*.6+.36,.3,.96),0,mix(A['a'],B['a'],m),s)
def metal(name,a,b,t1,t2,r1,r2,cov=(.5,.75),mb=.35,s=1.2,extra=None):
    s*=.5   # clean metal a, tarnish/rust b in patches
    A,B=scan(a),scan(b); m=ss(*cov,noise(70)*.55+nz(B['h']*.5+B['c'].mean(2)*.5)*.45); g=grade(A['c'],t1,.1,.8)*(.9+.2*noise(35))[...,None]
    h=blur(rng.random((N,N)).astype('f'),1.2)+blur(rng.random((N,N)).astype('f'),5)*3+blur(rng.random((N,N)).astype('f'),22)*14
    h2=blur(rng.random((N,N)).astype('f'),1.2)*.35+blur(rng.random((N,N)).astype('f'),7)*4+blur(rng.random((N,N)).astype('f'),26)*18
    c=mix(g,grade(B['c'],t2,.6),m)
    if extra: C=scan('rusty_metal_04'); k=ss(.60,.80,noise(9)*.35+noise(45)*.35+nz(C['c'][...,0]-C['c'][...,2])*.3)*extra; c=mix(c,grade(C['c'],(.30,.18,.115),.7,.8),k); m=np.clip(m+k*.8,0,1)
    n=mix(A['n']*[.35,.35,1]+fromh(h2,3)*[1,1,0],B['n'],m); r=mix(r1+.18*(noise(25)-.5)+.12*(noise(3)-.5),np.clip(B['r']*.3+r2,0,1),m); mt=mix(np.ones((N,N),'f'),np.full((N,N),mb,'f'),m)
    out(name,c,n,r,mt,None,s)
def scuffed(name,t1,t2,r,tarn,scr,base='Metal008',mb=.9,pit=1.,green=0.,brush=1.,turn=0):
    """worked metal from real scans, every size of detail from .5 to 200 mm: scratches, pits, casting skin, handling streaks, tarnish that sits low. t1 rubbed tone, t2 tarnish; tarn 0..1 amount, scr scratches"""
    A,P,V,F=scan(base),scan('PaintedMetal004'),scan('Metal058A'),scan('Metal009')
    if turn: P,V=[{q:(np.roll(np.rot90(x,turn),turn*431,1) if q!='n' else x) for q,x in z.items()} for z in (P,V)]      # no two metals share their scratches
    hp=lambda a,s:a-blur(a,s)
    l=A['c'].mean(2); d=hp(l,60); d/=d.std(); fine=hp(l,5); fine/=fine.std()                       # the scan's own marks, no clouds
    g=P['c'][...,1]; q=np.clip(hp(g,9)*3,0,1)*ss(.75,.35,blur(g,9)); q2=np.rot90(np.roll(q,777,0)); lines=np.clip(q+q2*.7,0,1)      # long single scratches, both ways
    v=hp(V['c'].mean(2),90); v/=v.std(); f=F['c'].mean(2); f=(f-f.mean())/f.std()
    k=np.clip(tarn+.16*np.clip(-d,-2.5,2.5)+.07*v+.05*fine,0,1)                              # tarnish keeps the scan's edges
    c=mix(np.array(t1)*np.ones((N,N,3)),np.array(t2)*np.ones((N,N,3)),k)*(1+.05*np.clip(fine,-3,3)+.035*brush*f+.04*np.clip(v,-2,2))[...,None]
    c=mix(c,np.minimum(np.array(t1)*1.35,.9)*np.ones((N,N,3)),np.clip(lines*scr*1.3,0,.8))
    low=np.clip(-fine-1.6,0,3)/3; c=c*(1-.55*low*pit)[...,None]                                         # dirt in the pits
    if green: gq=ss(.55,.95,k)*ss(.45,.75,noise(38)*.6+noise(9)*.4)*green; c=mix(c,np.array([.23,.33,.28])*np.ones((N,N,3))*(1+.08*np.clip(fine,-3,3))[...,None],gq); mb=mb*(1-0*gq)
    R=np.clip(r+.22*(k-tarn)*2+.035*np.clip(fine,-3,3)+.03*f-.12*lines*scr+.2*low,.12,.9)
    hh=-lines*scr*.55-low*1.1*pit+.10*np.clip(d,-2,2)+.10*np.clip(fine,-2.5,2.5)+.05*brush*f
    n=A['n']*[.8,.8,1]+fromh(hh,.55)*[1,1,0]
    n=n.copy(); n/=np.linalg.norm(n,axis=2,keepdims=True); S=lambda a,s:Image.fromarray((np.clip(a,0,1)*255).astype('u1')).save(O+f'T_KD_{name}_{s}.jpg',quality=93)
    S(c,'BaseColor'); S(n*.5+.5,'Normal'); S(np.dstack([1-.35*low,R,1-(1-mb)*k]),'ORM')
J=dict(
 StoneCream=lambda:bedded('StoneCream','Rock042S','sandstone_cracks','Travertine009',(.77,.70,.585),(.72,.645,.53),1.4,'rock_2'),      # limestone laid down in beds
 StoneGrey=lambda:stone('StoneGrey','rock_boulder_dry','worn_rock_natural_01',(.62,.575,.50),(.68,.62,.53),1.3,'rock_3'),
 Mortar=lambda:stone('Mortar','rock_3','rough_plaster_03',(.42,.385,.33),(.47,.43,.37),1.8),
 DeckStone=lambda:stone('DeckStone','Rock030','dark_rock_02',(.255,.245,.235),(.225,.215,.21),1.8),
 DeckStoneB=lambda:stone('DeckStoneB','Rock060','rock_surface',(.30,.285,.27),(.265,.25,.235),1.8),
 CeilRock=lambda:stone('CeilRock','rock_08','rock_face_04',(.47,.445,.41),(.37,.35,.325),1.8),
 Clay=lambda:stone('Clay','Clay002','terracotta_floor_tiles' if 0 else 'Clay009',(.60,.30,.20),(.48,.245,.175),2.4,'rock_3'),
 ClayPale=lambda:stone('ClayPale','Clay005','clay_plaster',(.66,.40,.28),(.55,.34,.25),1.4),
 Timber=lambda:timber('Timber','rough_wood',(.27,.195,.14)),
 TimberPale=lambda:pine('TimberPale',(.47,.36,.24)),
 Iron=lambda:metal('Iron','Metal041A','Metal015',(.40,.385,.375),(.30,.24,.20),.42,.42,(.36,.68),.6,1.6,1.0),
 IronWorn=lambda:metal('IronWorn','Metal055A','Metal015',(.56,.54,.52),(.33,.27,.225),.31,.42,(.48,.76),.75,1.4,.55),
 IronRust=lambda:metal('IronRust','Metal053A','rusty_metal_04',(.36,.33,.31),(.37,.225,.15),.5,.62,(.38,.62),.25,1.4),
 Brass=lambda:scuffed('Brass',(.70,.54,.30),(.40,.29,.17),.25,.26,.4,'Metal057C',brush=1.),      # rolled and rubbed bright: brush lines, long scratches
 BrassDull=lambda:scuffed('BrassDull',(.49,.37,.215),(.20,.155,.11),.42,.5,.35,'Metal047B',turn=1),      # left alone: tarnish in fine dark specks
 Steel=lambda:scuffed('Steel',(.66,.655,.64),(.43,.42,.41),.30,.30,.4,'Metal002',brush=.8,turn=2),
 RedPaint=lambda:redpaint(), Firebrick=lambda:brick(), Coal=lambda:coal(),
 RuinStone=lambda:ruinstone(), PalStone=lambda:palstone('PalStone',(.83,.735,.575),(.75,.65,.49)), PalGrey=lambda:palstone('PalGrey',(.58,.50,.395),(.49,.425,.335)),
 PaveWarm=lambda:stone('PaveWarm','rock_surface','Rock029',(.40,.365,.32),(.46,.415,.355),1.1,'rock_3'),
 Plaster=lambda:plaster(), GreenPaint=lambda:greenpaint(),
 BlackStone=lambda:blackstone(), Lacquer=lambda:lacquer(), Verdigris=lambda:verdigris(), Glaze=lambda:glaze(), Liquid=lambda:liquid(), Roast=lambda:roast(), Paper=lambda:paper(), Wax=lambda:wax(),
 Bronze=lambda:scuffed('Bronze',(.58,.40,.225),(.255,.165,.10),.36,.5,.3,'Metal017',green=.5,turn=2),      # cast: brown skin, bare where hands rub, green in the lows
 Cherry=lambda:timber2('Cherry','lacquered_cherry_wood',(.30,.135,.075)), Leather=lambda:cloth('Leather','brown_leather',(.30,.17,.095),1.2),
 Canvas=lambda:cloth('Canvas','rough_linen',(.50,.455,.37),2.),
 Cloth=lambda:cloth('Cloth','Fabric036',(.80,.79,.76),1.6),
 Sand=lambda:sand(),
 Marble=lambda:marble('Marble','Marble012',(.83,.76,.68),.95),
 MarbleRed=lambda:marble('MarbleRed','Marble016',(.40,.125,.115),1.1),
 Hessian=lambda:cloth('Hessian','hessian_230',(.46,.36,.245),2.))
def plaster():         # old lime plaster, near-white warm so that kd.tone tints it rose, ochre or cream; coats of different age, hairline cracks, rubbed thin in spots
    A,B=scan('rough_plaster_03'),scan('grey_plaster_02'); m=ss(.42,.6,noise(75)*.6+nz(B['c'].mean(2))*.4); c=mix(grade(A['c'],(.86,.80,.72),.2,.55),grade(B['c'],(.74,.68,.61),.2,.7),m)*(.88+.2*noise(180))[...,None]
    q=noise(26); k=ss(.008,.0,np.abs(q-.5))*ss(.6,.8,noise(90)); c=c*(1-.4*k[...,None]); out('Plaster',c,mix(A['n']*[.35,.35,1],B['n']*[.45,.45,1],m)+fromh(-k*.8,1.)*[1,1,0],np.clip(.72+.2*noise(20),.5,.98),0,None,1.1)
def palstone(name,t1,t2):   # dressed limestone for very big buildings: no single mark that would show as a repeat from far away; broad weather comes from vertex colour
    A,B=scan('worn_rock_natural_01'),scan('sandstone_cracks'); m=ss(.40,.60,noise(130)*.75+nz(B['h'])*.25)
    fl=lambda c:np.dstack([c[...,i]-blur(c[...,i],45)+c[...,i].mean() for i in range(3)])      # take the big patches out
    c=mix(grade(fl(A['c']),t1,.25,.9),grade(fl(B['c']),t2,.25,.9),m); q=noise(3); p=ss(.80,.93,q)*ss(.35,.7,noise(30)); c=c*(1-.28*p[...,None]); g=noise(18); c=c*(.95+.10*g)[...,None]
    out(name,c,mix(A['n'],B['n'],m)*[.7,.7,1]+fromh(-p*1.2,1.)*[1,1,0],np.clip(mix(A['r'],B['r'],m)*.4+.52,.4,.97),0,mix(A['a'],B['a'],m),1.2)
def greenpaint():      # dark green shutter paint, sun-faded, chipped to grey wood
    W=scan('rough_wood'); A=scan('PaintedMetal009'); ch=ss(.72,.86,noise(7)*.4+nz(W['h'])*.35+noise(60)*.25); p=grade(W['c'],(.115,.195,.15),.03,.35)*(.8+.4*noise(120))[...,None]
    c=mix(p,grade(W['c'],(.36,.31,.25),.2,.8),ch); out('GreenPaint',c,W['n']*[.6,.6,1],np.clip(.45+.3*ch+.15*(noise(15)-.5),.25,.95),0,None,1.)
def ruinstone():       # very old dressed stone: blue-grey, dissolved edges, damp green-brown film in the lows
    A,B=scan('rock_face_03'),scan('rock_surface'); m=ss(.4,.65,noise(90)); c=mix(grade(A['c'],(.33,.325,.30),.25,.75),grade(B['c'],(.27,.275,.26),.25,.75),m); w=ss(.6,.2,nz(blur(nz(A['h']),6)))*ss(.45,.75,noise(70)); c=mix(c,c*np.array([.62,.70,.50]),w*.8)
    out('RuinStone',c,mix(A['n']*[.8,.8,1],B['n'],m),np.clip(.78-.35*w+.1*noise(14),.3,.95),0,mix(A['a'],B['a'],m),1.)
def blackstone():      # near-black polished basalt, faint grey cloud, a few thin warm veins
    A,B,C=scan('dark_rock_02'),scan('Granite007A'),scan('marble_cliff_01'); m=ss(.45,.7,noise(90)); c=mix(grade(A['c'],(.115,.115,.125),.1,.35),grade(B['c'],(.15,.145,.15),.15,.35),m)
    q=noise(70)*.8+noise(16)*.2; v=ss(.012,.0,np.abs(q-.5))*ss(.5,.75,noise(110)); c=mix(c,np.broadcast_to(np.array([.42,.34,.24]),c.shape),v*.55)
    out('BlackStone',c,mix(A['n']*[.35,.35,1],B['n']*[.2,.2,1],m),np.clip(.30+.22*noise(60)+.12*(B['r']-.5)+.1*noise(4),.16,.85),0,None,1.)
def roast():      # browned meat and crust: patches from pink-brown to char, fat gloss, fibres
    st=np.repeat(rng.random((N,N//8)).astype('f'),8,1); fb=nz(blur(st,3.)); b=noise(60)*.55+noise(16)*.3+fb*.15; q=ss(.35,.65,b); ch=ss(.66,.9,noise(34)*.6+noise(8)*.4)
    c=mix(np.ones((N,N,3),'f')*np.array([.54,.33,.15]),np.ones((N,N,3),'f')*np.array([.35,.18,.07]),q)*(.82+.36*fb[...,None]); c=mix(c,np.ones_like(c)*np.array([.085,.055,.04]),ch*.85)
    out('Roast',c,fromh(noise(9)*5+fb*2.2+noise(3)*1.1+ch*2,1.),np.clip(.40+.34*ch+.2*(noise(20)-.5),.18,.92),0,None,1.)
def liquid():      # milk, soup, tea, paint, dirty water; tile 1 m: level surface, clear-cut eyes of fat and tiny bubbles in loose rafts, thin torn film; no veins, no cracks
    y,x=np.mgrid[-40:41,-40:41].astype('f'); dep=np.zeros((N,N),'f'); rim=dep.copy(); R=np.random.default_rng(8); raft=ss(.45,.8,noise(110)*.6+noise(30)*.4); s=2048/N
    for _ in range(9000):
        a,b=R.integers(0,N,2)
        if raft[a,b]<R.random(): continue
        r=min(30.,(1.5+R.exponential(3.2))/s*(1.6 if R.random()<.1 else 1)); q=np.hypot(x,y*(1+.15*R.random())); d=np.clip(r-q+.5,0,1); e=np.exp(-((q-r)/1.1)**2); iy=(np.arange(-40,41)+a)%N; ix=(np.arange(-40,41)+b)%N; k=np.ix_(iy,ix)
        dep[k]=np.maximum(dep[k],d*R.uniform(.4,1)); rim[k]=np.maximum(rim[k],e)
    film=ss(.49,.53,noise(75)*.55+noise(22)*.3+noise(7)*.15); c=np.ones((N,N,3),'f')*np.array([.79,.75,.69]); c=c*(1+.10*film[...,None])*(1+.16*dep[...,None])*(1-.20*rim[...,None])*(.97+.06*noise(200)[...,None])
    out('Liquid',c,fromh(dep*1.3+film*.5+noise(60)*3,1.),np.clip(.10+.22*film+.16*rim-.03*dep,.05,.6),0,None,1.)
def paper():
    A=scan('Paper001'); B=scan('Paper006'); m=ss(.4,.65,noise(120)); c=mix(grade(A['c'],(.80,.73,.58),.3,1.3),grade(B['c'],(.72,.63,.46),.3,1.3),m); f=ss(.66,.95,noise(70)*.6+noise(18)*.4)      # damp foxing
    folds=np.zeros((N,N),'f'); yy,xx=np.mgrid[0:N,0:N].astype('f')      # straight fold lines, as a sheet once folded in a pocket; never wandering contours (they read as worms)
    for q,w in((.21*N,1.),(.71*N,.6)): folds+=w*np.exp(-((yy-q)/3.)**2); folds+=w*.7*np.exp(-((xx-q*1.13)/3.)**2)
    folds*=.35+.65*noise(60); fib=blur(rng.random((N,N)).astype('f'),1.1); fib=(fib-fib.mean())/fib.std()
    c=c*(1-.22*f[...,None]*np.array([.6,1.,1.5]))*(1-.13*np.clip(folds,0,1)[...,None])*(1+.018*fib[...,None]); n=mix(A['n'],B['n'],m)*[.6,.6,1]+fromh(folds*1.1+fib*.12+noise(50)*2.5,1.)*np.array([1,1,0])
    out('Paper',c,n,np.clip(.78+.12*(noise(30)-.5),.5,.95),0,None,1.)
def wax():      # candle wax, dough, tile .5 m or so: milky ground, soft beads and runs that set, shallow dents, dust and soot specks caught in it; no lines (they read as wood)
    R=np.random.default_rng(12); y,x=np.mgrid[-40:41,-40:41].astype('f'); bead=np.zeros((N,N),'f'); 
    for _ in range(1900):
        a,b=R.integers(0,N,2); r=4+R.exponential(7.); r=min(r,34); q=np.hypot(x*(1+.5*R.random()),y); d=np.clip(1-(q/r)**2,0,1)**.7*R.choice([1,1,-.7]); k=np.ix_((np.arange(-40,41)+a)%N,(np.arange(-40,41)+b)%N); bead[k]=np.where(np.abs(d)>np.abs(bead[k]),d,bead[k])
    sp=blur((R.random((N,N))>.99994-.0002*ss(.6,.9,noise(120))).astype('f')*R.random((N,N)).astype('f'),1.1); sp=np.clip(sp/sp.max()*1.3,0,1); s=noise(170)*.6+noise(45)*.4; g=noise(12)*.6+noise(5)*.4
    c=np.array([.86,.79,.63])*(.93+.10*s[...,None])*(1+.055*bead[...,None])*(1+.05*(g[...,None]-.5)); c=mix(c,np.ones_like(c)*np.array([.36,.28,.19]),sp*.75)
    out('Wax',c,fromh(bead*2.0+noise(60)*6+g*.8,1.),np.clip(.40-.10*bead+.22*(noise(26)-.5)+.12*(g-.5),.16,.75),0,None,1.)
def crackle(n,seed,w=.045):
    """fine craze lines as in old glaze and lacquer: cell borders of a tiling random pattern, 1 on the line"""
    R=np.random.default_rng(seed); J=R.random((n,n,2)); y,x=np.mgrid[:N,:N].astype('f')*(n/N); wa=blur(R.random((N,N)).astype('f'),9); wa=(wa-wa.mean())/wa.std()*.10; y=y+wa; x=x+np.roll(wa,300,1); i,j=np.floor(y).astype(int),np.floor(x).astype(int); a=np.full((N,N),9.,'f'); b=a.copy()
    for dy in(-1,0,1):
        for dx in(-1,0,1):
            q=J[(i+dy)%n,(j+dx)%n]; d=np.hypot(i+dy+q[...,0]-y,j+dx+q[...,1]-x).astype('f'); b=np.where(d<a,a,np.minimum(b,d)); a=np.minimum(a,d)
    return ss(w,0,b-a)
def lacquer():         # many thin coats of oxblood: cloudy depth, fine crackle, a few rubbed spots
    A,B=scan('Granite004A'),scan('rusty_metal_02'); l=noise(45)*.45+noise(9)*.2+nz(B['c'].mean(2))*.35; c=np.array([.17,.018,.022])+(l[...,None]-.5)*np.array([.17,.03,.028])+(nz(A['c'].mean(2))[...,None]-.5)*np.array([.05,.008,.008])
    F=scan('Metal009')['c'].mean(2); F=np.rot90((F-F.mean())/F.std()); M=scan('Metal046B')['c'].mean(2); M=M-blur(M,40); M/=M.std(); patch=ss(.25,.75,noise(120))
    k=np.maximum(crackle(46,3)*patch,crackle(120,4,.07)*.55*(1-patch*.5)); c=c*(1+.10*F+.10*np.clip(M,-2.5,2.5))[...,None]; c=c+np.clip(M-1.3,0,1.5)[...,None]*np.array([.10,.035,.03]); c=c*(1-.62*k[...,None])
    out('Lacquer',np.clip(c,.012,1),fromh(k*-.9+F*.05+M*.06,.7),np.clip(.16+.14*noise(50)+.3*k+.05*F+.07*np.clip(M,-2,2),.08,.6),0,None,1.)
def glaze():          # potter's glaze, near white so that kd.tone gives it any colour: smooth, pooled darker and lighter, fine crackle, iron specks, few bare spots
    B=scan('grey_plaster_02'); l=noise(60)*.55+noise(16)*.25+nz(B['c'].mean(2))*.2; c=np.array([.80,.765,.70])*(.86+.24*l)[...,None]
    G_=scan('Granite004A')['c'].mean(2); G_=G_-blur(G_,14); G_/=G_.std(); w=blur(rng.random((N,N)).astype('f'),1.6); sp=ss(np.percentile(w,99.0),np.percentile(w,99.7),w); p=noise(90)
    k=np.maximum(crackle(34,5)*ss(.2,.6,p),crackle(95,6,.07)*.6*ss(.75,.35,p)); run=blur(rng.random((N,N)).astype('f'),3); run=np.fft.irfft2(np.fft.rfft2(run)*np.exp(-2*np.pi**2*(np.fft.fftfreq(N)[:,None]**2*60**2)),(N,N)); run=nz(run)      # glaze runs down as it melts
    c=c*(1-.40*k[...,None]*np.array([.8,1,1.2]))*(1-.55*sp[...,None])*(.96+.07*run)[...,None]*(1+.045*np.clip(G_,-2.5,2.5))[...,None]; out('Glaze',np.clip(c,.02,1),fromh(k*-.7+run*.12+l*1.5+G_*.04,.8),np.clip(.16+.12*noise(40)+.3*k+.08*run,.08,.7),0,None,.9)
def verdigris():       # old copper sheet: sea-green bloom with brown metal showing through and pale runs
    A,B,D=scan('Metal058A'),scan('Metal018'),scan('rusty_metal_04'); m=ss(.02,.34,noise(55)*.5+nz(D['h'])*.25+nz(B['h'])*.25); g=grade(B['c'],(.36,.47,.42),.05,.8)*(.82+.36*noise(22))[...,None]
    r=ss(.55,.9,blur(rng.random((N,N)).astype('f'),1)*0+noise(12)*nz(A['c'].mean(2))); g=mix(g,g*np.array([1.25,1.2,1.18]),r*.6); c=mix(grade(A['c'],(.33,.215,.14),.2,.9),g,m); out('Verdigris',c,mix(A['n']*[.4,.4,1],B['n']*[.3,.3,1],m),np.clip(.38+.35*m+.12*noise(8),.2,.95),1-m*.85,None,1.)
def timber2(name,a,t):
    A=turned(scan(a)); out(name,grade(A['c'],t,.2,1.5)*(.86+.28*noise(110))[...,None],A['n'],np.clip(.24+.25*noise(40)+.2*nz(A['r']),.15,.8),0,None,1.)
def turned(A): return {q:np.rot90(x) if q!='n' else np.dstack([np.rot90(x)[...,1]*-1,np.rot90(x)[...,0],np.rot90(x)[...,2]]) for q,x in A.items()}
def pine(name,t):       # knotty pine: wide soft rings, dark resin knots, planed long ago and gone grey-gold, soft wood worn lower than the rings
    A=scan('coated_pine'); A={q:np.rot90(x) if q!='n' else np.dstack([np.rot90(x)[...,1]*-1,np.rot90(x)[...,0],np.rot90(x)[...,2]]) for q,x in A.items()}; l=A['c'].mean(2); g=(l-blur(l,70)); g/=g.std()
    c=np.array(t)*(1+.19*np.clip(g,-3.2,2.2))[...,None]*(.88+.24*noise(120))[...,None]; w=ss(.5,.8,noise(80)*.6+noise(14)*.4); c=mix(c,c.mean(2,keepdims=True)*np.array([1.04,1.,.93]),w*.55)
    out(name,np.clip(c,.02,1),A['n']+fromh(np.clip(-g,-2,2)*-.35,1.)*[1,1,0],np.clip(.62+.14*(noise(30)-.5)-.05*np.clip(g,-2,2),.35,.95),0,A['a'],1.3)
def bedded(name,a,b,bed,t1,t2,s,pit):      # stone() with the faint layers it was laid down in
    T=scan(bed); l=T['c'].mean(2); l=l-blur(l,120); l/=l.std(); o0=out
    def o2(nm,c,n,r,m=0.,a_=None,s_=1.): f=(.35+.65*noise(90))*np.clip(l,-2.5,2.5); o0(nm,np.clip(c*(1+.085*f)[...,None],.02,1),n+fromh(f*.5,1.)*[1,1,0],np.clip(r-.03*f,.2,.97),m,a_,s_)
    globals()['out']=o2
    try: stone(name,a,b,t1,t2,s,pit)
    finally: globals()['out']=o0
def endgrain():      # T_KG_EndGrain: a sawn log end. R tone (.5 = even), G height; the bark side is filled in
    A=scan('TreeEnd003'); l=A['c'].mean(2); y,x=np.mgrid[:N,:N]/N-.5; k=ss(.415,.375,np.hypot(x,y)); w=blur(k,60)+1e-3; l=l*k+(1-k)*float((l*k).sum()/k.sum()); d=l-blur(l,110); d=d/d[k>.5].std(); f=l-blur(l,8); f/=f[k>.5].std()
    v=np.clip(.5+(.10*np.clip(d,-4,2.2)+.05*np.clip(f,-3,3))*k,0,1); h=np.clip(.5+(A['h']-blur(A['h'],80))*2.2*k+.03*np.clip(f,-3,3)*k,0,1); Image.fromarray((np.dstack([v,h,k])*255).astype('u1')).save(O+'T_KG_EndGrain.png'); print('endgrain')
def cloth(name,a,t,s):       # woven cloth, uneven fading and grime in broad patches
    A=scan(a); g=ss(.55,.9,noise(90)*.85+noise(20)*.15); c=grade(A['c'],t,.3,.9)*(.95+.10*noise(130))[...,None]; c=mix(c,c*np.array([.90,.88,.85]),g*.35)
    out(name,c,A['n'],np.clip(A['r']*.3+.62,.5,.98),0,A['a'],s)
def timber(name,a,t):
    A=scan(a); c=grade(A['c'],t,.3,.85)*(.88+.24*noise(120))[...,None]; out(name,c,A['n'],np.clip(A['r']*.5+.38,.4,.95),0,A['a'],1.5)
def redpaint():
    A=scan('PaintedMetal004'); ch=ss(.25,.5,A['c'][...,1]); g=scan('green_metal_rust'); p=grade(g['c'],(.33,.085,.06),.0,.7)*(.85+.3*noise(80))[...,None]
    c=mix(p,np.broadcast_to(np.array([.24,.2,.18]),p.shape)*(.8+.4*noise(6))[...,None],ch); out('RedPaint',c,g['n']+A['n']*[.35,.35,0],np.clip(.42+.2*ch+.2*(noise(20)-.5),.2,1),ch*.8,None,1.2)
def brick():
    A,B=scan('factory_brick'),scan('medieval_red_brick'); c=grade(A['c'],(.42,.31,.24),.45,1.1)*(.8+.35*noise(90))[...,None]; out('Firebrick',c,A['n'],np.clip(A['r']*.5+.45,.4,1),0,A['a'],1.5)
def sand():   # pale arena sand, damp patches a little darker, few coarse grains
    A=scan('coast_sand_01'); c=grade(A['c'],(.66,.56,.42),.3,.9)*(.86+.28*noise(120))[...,None]*(1-.18*ss(.6,.95,noise(45)))[...,None]; out('Sand',c,A['n'],np.clip(A['r']*.3+.65,.6,.98),0,A['a'],1.2)
def marble(name,a,t,con):   # polished marble: soft cloud, fine veins, faint honey blush, gloss slightly uneven from use
    A=scan(a); v=nz(A['c'].mean(2)); l=noise(110)*.6+noise(35)*.4; c=np.array(t)*(.93+.14*l)[...,None]; b=(v-.6)*con*.32; c=c+b[...,None]*np.array([1,.97,.92])*np.array(t)**.35; c=mix(c,c*np.array([1.02,.97,.92]),ss(.3,1.,noise(150))*.6)
    out(name,np.clip(c,.02,.95),fromh(v*.5+noise(3)*.25,.6),np.clip(.13+.10*noise(40)+.05*noise(7),.08,.4),0,None,.6)
def coal():   # emissive bed: BaseColor dark, extra Emissive map
    A=scan('gray_rocks'); h=nz(A['h']); c=grade(A['c'],(.09,.075,.07),.1,.4); hot=ss(.62,.1,h)*(.35+.65*noise(60)); e=np.dstack([hot**.8,hot**2*.36,hot**4.5*.07])
    out('Coal',c,A['n'],A['r']*.3+.6,0,A['a'],1.5); Image.fromarray((np.clip(e,0,1)*255).astype('u1')).save(O+'T_KD_Coal_Emissive.jpg',quality=94)
J2=dict(EndGrain=endgrain)
