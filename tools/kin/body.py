"""A whole kin: the pawn's body with its own sliders, the animal's head, paws, tail and coat, dressed and posed for a picture."""
from pan1 import *; from ears import seated; from face import settle,carry,moved,teeth,jawmove; from expr import MIX
import paws,os
BUILD={'CreatorFemale':{'ShapeWaistLo':.4,'ShapeHipsHi':.35,'ShapeThighsHi':.35,'Muscular':.25},
       'CreatorMale':{'Muscular':.5,'ShapeShouldersHi':.3,'ShapeNeckHi':.5,'ShapeWaistLo':.3}}
ARM=lambda s:['upperarm_'+s,'lowerarm_'+s,'hand_'+s,'lowerarm_twist_01_'+s,'lowerarm_twist_02_'+s,'arm_soft_'+s,'upperarm_twist_01_'+s]+[f'{f}_0{i}_{s}' for f in paws.FN for i in(1,2,3)]
def rod(ax,deg):
    a=np.asarray(ax,float); a/=np.linalg.norm(a); t=np.radians(deg); K=np.array([[0,-a[2],a[1]],[a[2],0,-a[0]],[-a[1],a[0],0]]); return np.eye(3)+np.sin(t)*K+(1-np.cos(t))*K@K
def poses(D,p):
    """[(pivot, turn, bones that go along)] innermost first"""
    b=list(D['bones']); h=lambda n:D['bh'][b.index(n)]*100.; out=[]
    for s,k in(('l',1),('r',-1)):
        f=[x for x in ARM(s) if x[:4] not in('uppe','arm_')]; 
        out.append((h('lowerarm_'+s),rod([1,0,0],p.get('elbow_'+s,0)),f)); out.append((h('upperarm_'+s),rod([1,0,0],p.get('swing_'+s,0))@rod([0,1,0],k*p.get('arm_'+s,0)),ARM(s)))
    out.append((h('head'),rod([0,0,1],p.get('turn',0))@rod([1,0,0],p.get('nod',0))@rod([0,1,0],p.get('tip',0)),['head'])); out.append((h('neck_01'),rod([0,0,1],p.get('turn',0)*.6),['neck_01','head']))
    return out
def pose(P,W,g,S,vec=None):
    P=P.copy(); g=list(g)
    for pv,R,names in S:
        w=W[:,[g.index(n) for n in names if n in g]].sum(1)[:,None].clip(0,1); P=P+w*((P-pv)@R.T+pv-P)
        if vec is not None: vec=vec+w*(vec@R.T-vec)
    return P if vec is None else (P,vec)
def preset(D,pre,B):
    K=list(D[pre+'keys']); return sum(D[pre+'d'][K.index(k)]*100.*v for k,v in B.items() if k in K)
def bodyfields(sex,D,P,N,pad,c):
    """how the coat lies on the body: along the limbs, down the trunk; how long; where it is bare"""
    g=list(D['body_g']); W=D['body_w']; b=list(D['bones']); h=lambda n:D['bh'][b.index(n)]*100.; w=sex=='CreatorFemale'; n=len(P); d=np.zeros((n,3)); L=np.zeros(n)
    LT,LA,LF,LH,LG,LC=np.array((.36,.36,.55,.20,.36,.45) if w else (.85,.8,1.35,.38,.85,1.1))*(1.35 if KIN=='wolf' else 1.2 if KIN=='fox' else 1)
    for i,q in enumerate(g):
        s=q[-1]; k=1 if s=='l' else -1; v=np.array([0,0,-1.]); ln=LT
        if q.startswith(('upperarm','clavicle','arm_soft')): v=unit(h('lowerarm_'+s)-h('upperarm_'+s)); ln=LA
        elif q.startswith('lowerarm'): v=unit(h('hand_'+s)-h('lowerarm_'+s)); ln=LF
        elif q.startswith('hand'): v=unit(h('middle_01_'+s)-h('hand_'+s)); ln=LH*1.15
        elif q[:-5] in paws.FN: v=unit(h(q[:-5]+'_03_'+s)-h(q[:-5]+'_01_'+s)); ln=LH*.8
        elif q.startswith(('thigh','butt')): ln=LG
        elif q.startswith('calf'): ln=LC
        elif q.startswith(('foot','ball')): v=unit((h('ball_'+s)-h('foot_'+s))*[1,1,.5]); ln=LH*1.3
        d+=W[:,i:i+1]*v; L+=W[:,i]*ln
    x,y,z=P.T; neck=h('neck_01')[2]
    trunk=W[:,[i for i,q in enumerate(g) if q.startswith(('spine','pelvis','clav','breast','belly'))]].sum(1); d+=(trunk*.35*np.clip(x/12,-1,1))[:,None]*[1,0,0]
    front=ss(.2,.8,-N[:,1]); 
    if not w: # a man carries a heavier coat on chest, shoulders and the back of the neck
        L+=trunk*(1.5*np.exp(-(x/7)**2-((z-(neck-10))/9)**2)*front+.7*ss(neck-16,neck-4,z)); L+=W[:,g.index('upperarm_l')]*.35+W[:,g.index('upperarm_r')]*.35
    else: L+=trunk*.35*np.exp(-(x/5)**2-((z-(neck-5))/5)**2)*front
    # longer coat where it hangs: behind the elbow and forearm, the back of the thigh and calf, over the shoulders, round the ankle
    s_=lambda *n_:W[:,[i for i,q in enumerate(g) if q.startswith(n_)]].sum(1); el=np.minimum(np.linalg.norm(P-h('lowerarm_l'),axis=1),np.linalg.norm(P-h('lowerarm_r'),axis=1)); bk=ss(-.1,.8,N[:,1]); k_=(.55 if w else 1.)*(1.35 if KIN=='wolf' else 1.2 if KIN=='fox' else 1.)
    L+=k_*(1.5*np.exp(-(el/6.)**2)*bk+.9*s_('lowerarm')*bk+.8*s_('thigh')*bk+.7*s_('calf')*bk+.30*s_('upperarm','clavicle')*ss(-.6,.9,N[:,2])+(1.5*np.exp(-(x/9)**2)*ss(neck-22,neck-2,z)*bk)*np.clip(trunk+s_('neck'),0,1))
    d=unit(d-(d*N).sum(1)[:,None]*N); bare=np.clip(pad*1.6,0,1)
    if not w: # the pawn's own skin stays skin here
        K=list(D['body_keys']); q=np.linalg.norm(D['body_d'][K.index('GenitalLarge')],axis=1); bare=np.maximum(bare,ss(.05,.25,q/q.max()))
    else: # and hers by the same rule
        import bare_skin; K=list(D['body_keys']); bare=np.maximum(bare,bare_skin.bare(D['body_co'].astype(float),{k:D['body_d'][K.index(k)] for k in bare_skin.SLIDERS if k in K}))
    return d,L,bare
def tail(D,ln,r0,r1,bend,n=64,k=20):
    "along a curve given as turns; starts at the pawn's own first tail bone"
    b=list(D['bones']); p=D['bh'][b.index('tail_01')]*100*[0,1,1]+[0,-3.0,1.0]; t=np.linspace(0,1,n); st=ln/(n-1); yaw=np.interp(t,*bend['yaw']); pit=np.interp(t,*bend['pitch']); T_=np.stack([np.sin(np.radians(yaw))*np.cos(np.radians(pit)),np.cos(np.radians(yaw))*np.cos(np.radians(pit)),np.sin(np.radians(pit))],1)
    C=p+np.cumsum(T_*st,0); R=np.interp(t,[0,.12,.8,1],[r0,r0*.86,r1,r1*.8])*np.sqrt(np.clip(1-np.clip((t-.965)/.036,0,1)**2,.0,1)); up=np.array([0,0,1.]); P=[];
    for i in range(n):
        s=unit(np.cross(T_[i],[1,.01,0] if abs(T_[i][2])>.95 else up)); u=np.cross(s,T_[i]); a=np.linspace(0,2*np.pi,k,endpoint=False)[:,None]; P.append(C[i]+max(R[i],.02)*(np.cos(a)*s+np.sin(a)*u))
    F=[[i*k+j,i*k+(j+1)%k,(i+1)*k+(j+1)%k,(i+1)*k+j] for i in range(n-1) for j in range(k)]; P=np.array(P).reshape(-1,3); N=unit(P-np.repeat(C,k,0)); return P,F,np.repeat(T_,k,0),N,np.repeat(t,k)
# ---- coats -------------------------------------------------------------
COATS=dict(
 black=dict(base=(.017,.0125,.0095),spot=(.0065,.0055,.005),fill=(.012,.009,.007),pale=(.022,.018,.015),skin=(.026,.021,.020),nose=(.05,.032,.030),pattern='rosette'),
 leopard=dict(base=(.42,.235,.085),spot=(.016,.011,.008),fill=(.27,.135,.045),pale=(.66,.58,.47),skin=(.10,.055,.04),nose=(.30,.12,.10),pattern='rosette'),
 snow=dict(base=(.42,.39,.34),spot=(.045,.04,.037),fill=(.28,.25,.21),pale=(.72,.69,.64),skin=(.13,.09,.08),nose=(.22,.12,.11),pattern='rosette'),
 tawny=dict(base=(.36,.20,.095),spot=(.30,.16,.07),mark=(.05,.03,.02),fill=(.30,.16,.07),pale=(.62,.52,.40),skin=(.11,.06,.045),nose=(.32,.14,.12),pattern='none'))
if KIN=='wolf': COATS=dict(
 grey=dict(base=(.135,.115,.092),spot=(.03,.027,.025),fill=(.3,.2,.1),pale=(.46,.42,.355),mark=(.045,.038,.034),warm=(.20,.115,.06),skin=(.028,.023,.022),nose=(.012,.011,.011),pattern='wolf'),
 black=dict(base=(.022,.019,.017),spot=(.007,.0065,.006),fill=(.02,.02,.02),pale=(.075,.066,.058),mark=(.008,.007,.007),warm=(.04,.028,.02),skin=(.022,.019,.019),nose=(.010,.009,.009),pattern='wolf'),
 white=dict(base=(.66,.62,.54),spot=(.40,.35,.28),fill=(.6,.6,.6),pale=(.80,.78,.73),mark=(.42,.36,.29),warm=(.60,.50,.37),skin=(.16,.11,.10),nose=(.03,.024,.024),pattern='wolf'),
 red=dict(base=(.33,.17,.075),spot=(.05,.032,.022),fill=(.3,.2,.1),pale=(.66,.56,.44),mark=(.07,.04,.028),warm=(.40,.19,.075),skin=(.07,.04,.032),nose=(.04,.02,.018),pattern='wolf'))
if KIN=='fox': COATS=dict(   # spot: the black stockings and ear backs; mark: the stripe from eye to nose
 red=dict(base=(.37,.112,.020),spot=(.013,.0095,.008),fill=(.3,.2,.1),pale=(.74,.68,.58),mark=(.10,.035,.014),warm=(.45,.165,.038),skin=(.030,.022,.020),nose=(.012,.010,.010),pattern='fox'),
 silver=dict(base=(.030,.028,.028),spot=(.008,.0075,.0075),fill=(.02,.02,.02),pale=(.055,.053,.053),mark=(.008,.0075,.0075),warm=(.15,.147,.147),skin=(.022,.019,.019),nose=(.010,.009,.009),pattern='fox'),
 arctic=dict(base=(.76,.74,.70),spot=(.62,.58,.53),fill=(.6,.6,.6),pale=(.86,.85,.83),mark=(.50,.45,.39),warm=(.66,.62,.56),skin=(.055,.043,.040),nose=(.014,.012,.012),pattern='fox'),
 sand=dict(base=(.60,.395,.205),spot=(.34,.19,.085),fill=(.3,.2,.1),pale=(.82,.75,.65),mark=(.27,.14,.06),warm=(.66,.47,.27),skin=(.12,.070,.052),nose=(.018,.013,.012),pattern='fox'))
# the eyes of each coat: the iris next to the pupil, then towards its rim (eyes.py)
IRIS=dict(black=((.46,.30,.045),(.44,.43,.10)),leopard=((.42,.33,.07),(.50,.40,.10)),snow=((.33,.36,.24),(.34,.42,.38)),tawny=((.40,.26,.07),(.42,.33,.11)))
if KIN=='wolf': IRIS=dict(grey=((.62,.40,.10),(.44,.20,.030)),black=((.64,.44,.10),(.50,.26,.035)),white=((.55,.42,.16),(.42,.25,.06)),red=((.56,.33,.07),(.40,.165,.024)))
if KIN=='fox': IRIS=dict(red=((.58,.30,.045),(.44,.155,.018)),silver=((.60,.36,.06),(.48,.20,.024)),arctic=((.42,.25,.07),(.30,.13,.028)),sand=((.40,.19,.045),(.25,.090,.018)))
if KIN=='lizard': COATS=dict(   # spot: dark bars; warm: head and flanks; mark: the stripe behind the eye; skin: the lids; nose: hardly seen
 green=dict(base=(.082,.150,.028),spot=(.014,.026,.009),warm=(.215,.205,.030),pale=(.40,.36,.155),mark=(.014,.018,.011),skin=(.055,.062,.035),nose=(.05,.045,.030),pattern='scales'),
 sand=dict(base=(.375,.235,.115),spot=(.105,.050,.026),warm=(.48,.235,.085),pale=(.66,.55,.39),mark=(.055,.028,.017),skin=(.16,.095,.055),nose=(.12,.07,.045),pattern='scales'),
 black=dict(base=(.0125,.0135,.017),spot=(.005,.0052,.006),warm=(.022,.029,.036),pale=(.070,.066,.062),mark=(.006,.006,.007),skin=(.022,.022,.024),nose=(.02,.018,.018),pattern='scales'),
 bronze=dict(base=(.225,.125,.040),spot=(.095,.048,.016),warm=(.33,.185,.052),pale=(.50,.335,.135),mark=(.070,.034,.012),skin=(.16,.10,.06),nose=(.10,.06,.035),pattern='scales'),
 gold=dict(base=(.27,.130,.032),spot=(.085,.038,.011),warm=(.43,.215,.042),pale=(.50,.335,.135),mark=(.070,.034,.012),skin=(.16,.10,.06),nose=(.10,.06,.035),pattern='scales'),
 rust=dict(base=(.060,.098,.150),spot=(.014,.021,.042),warm=(.40,.088,.014),pale=(.40,.26,.13),mark=(.012,.016,.028),skin=(.10,.045,.028),nose=(.07,.04,.03),pattern='scales'))
if os.environ.get('FACE')=='human': [c_.update(skin=tuple(a*b for a,b in zip(c_['warm'],(.82,.68,1.35)))) for c_ in COATS.values()]      # the lips and lids of the lizard-kin's second face (PawnKin.cpp has the same rule)
if KIN=='lizard': IRIS=dict(green=((.80,.56,.085),(.56,.25,.028)),sand=((.74,.55,.16),(.50,.28,.05)),black=((.82,.30,.035),(.55,.085,.012)),gold=((.80,.50,.06),(.50,.23,.022)),bronze=((.80,.50,.06),(.50,.23,.022)),rust=((.70,.60,.24),(.42,.33,.10)))
if KIN=='snake': COATS=dict(   # spot: diamonds; warm: their rims and the flanks
 emerald=dict(base=(.017,.088,.020),spot=(.0045,.018,.008),warm=(.105,.205,.026),pale=(.27,.34,.10),mark=(.007,.014,.008),skin=(.030,.045,.026),nose=(.020,.026,.018),pattern='scales'),
 copper=dict(base=(.250,.105,.035),spot=(.060,.020,.009),warm=(.46,.25,.080),pale=(.60,.44,.27),mark=(.035,.013,.007),skin=(.10,.055,.030),nose=(.06,.034,.02),pattern='scales'),
 mamba=dict(base=(.0165,.0175,.020),spot=(.006,.0062,.0072),warm=(.040,.043,.046),pale=(.115,.108,.098),mark=(.005,.005,.006),skin=(.018,.018,.020),nose=(.014,.013,.013),pattern='scales'),
 ivory=dict(base=(.66,.56,.38),spot=(.62,.33,.075),warm=(.78,.70,.52),pale=(.84,.80,.70),mark=(.52,.26,.07),skin=(.52,.30,.24),nose=(.40,.20,.16),pattern='scales'),
 coral=dict(base=(.30,.026,.014),spot=(.012,.010,.011),warm=(.62,.42,.10),pale=(.60,.40,.24),mark=(.010,.008,.008),skin=(.06,.02,.016),nose=(.03,.014,.012),pattern='scales'),
 azure=dict(base=(.022,.105,.165),spot=(.006,.018,.042),warm=(.075,.235,.235),pale=(.38,.44,.40),mark=(.006,.012,.026),skin=(.022,.040,.052),nose=(.016,.022,.028),pattern='scales'))
if KIN=='snake': IRIS=dict(emerald=((.95,.70,.10),(.70,.10,.010)),copper=((.80,.46,.08),(.46,.17,.02)),mamba=((.62,.62,.50),(.30,.31,.24)),ivory=((.82,.30,.16),(.55,.08,.04)),coral=((.85,.56,.08),(.60,.26,.02)),azure=((.88,.72,.20),(.60,.36,.04)))
def centres(P,sp_,rng):
    "points over the skin, further apart where the marks are bigger"
    i=rng.permutation(len(P)); T_=cKDTree(P); free=np.ones(len(P),bool); out=[]
    for q in i:
        if free[q]: out.append(q); free[T_.query_ball_point(P[q],sp_[q])]=False
    return np.array(out)
def paint(Q,C,size,co,rng,solid,light,dark=None):
    """coat colour at points Q (rest pose). C centres, size their radius, solid: 1 = plain spot, 0 = rosette"""
    k=COATS[co] if isinstance(co,str) else co; n=len(Q); col=np.ones((n,1))*np.array(k['base']); col=col*(1-light[:,None])+light[:,None]*np.array(k['pale'])
    if k['pattern']=='rosette' and len(C):
        d,i=cKDTree(C).query(Q); s=size[i]; r=d/s; v=Q-C[i]; ph=(i*2.399)%6.283; an=np.arctan2(v[:,2],v[:,0]+v[:,1]*.7)+ph; r=r*(1+.13*np.sin(3*an)+.09*np.sin(5*an+i))
        gap=np.sin(an*(2+i%2)+i*1.7)>.80; ring=ss(.44,.54,r)*ss(1.0,.86,r)*(1-gap*.9); dot=ss(.78,.62,r); so=solid[i]; m=(ring*(1-so)+dot*so)[:,None]; f=(ss(.62,.5,r)*(1-so)*.75)[:,None]
        col=col*(1-f)+f*np.array(k['fill']); col=col*(1-m)+m*np.array(k['spot'])
    if dark is None: return col
    if k['pattern']=='wolf':   # banded guard hairs: warm patches between, and hairs that end black, more of them where the back is dark
        wm=np.exp(-((np.sin(Q[:,2]*.21+Q[:,0]*.13)+np.cos(Q[:,1]*.19))/1.1)**2)[:,None]*(1-light[:,None])*.6; col=col*(1-wm)+wm*np.array(k['warm'])
        t=(rng.random(n)<.12+.80*dark-.10*light)[:,None]*(.60+.40*dark[:,None]); return col*(1-t)+t*np.array(k['spot'])
    if k['pattern']=='fox':   # a clean coat: lighter patches between, solid dark where it is dark, hairs of both where they meet
        wm=np.exp(-((np.sin(Q[:,2]*.21+Q[:,0]*.13)+np.cos(Q[:,1]*.19))/1.1)**2)[:,None]*(1-light[:,None])*.6; col=col*(1-wm)+wm*np.array(k['warm'])
        t=(rng.random(n)<ss(.12,.62,dark))[:,None]*.94; return col*(1-t)+t*np.array(k['spot'])
    return col*(1-dark[:,None])+dark[:,None]*np.array(k.get('mark',k['spot']))
_LC=None
def animalface(col,X,w,K,coat):
    "the real animal's own markings on the head, recoloured for the coat"
    global _LC
    if coat!='black' or not os.path.exists('leocol.npz'): return col
    if _LC is None: Z=np.load('leocol.npz'); _LC=(cKDTree(Z['p']),Z['c'],Z['soft'])
    out=col.copy(); i=np.where(w>.01)[0]
    if not len(i): return out
    d,j=_LC[0].query(X[i],k=2); f=(w[i]*ss(1.6,.7,d[:,0]))[:,None]; c=_LC[1][j].mean(1); so=_LC[2][j[:,0]]; lum=lambda q:(q@[.3,.55,.15])[:,None]
    if coat=='leopard': r=c*K.get('gain',1.25)
    elif coat=='snow': m=np.clip(lum(c)/.34,0,1.5); r=np.array(K['spot'])+(np.array(K['base'])*1.25-np.array(K['spot']))*m
    elif coat=='black': r=np.array(K['base'])*(.42+1.5*np.clip(lum(c),0,.5)+.6*np.clip(lum(so),0,.5))
    else: m=np.clip(lum(so)/.24,.25,2.2); r=np.array(K['base'])*(1-.55*ss(1.2,1.9,m))*np.minimum(m,1.15)+np.array(K['pale'])*.75*ss(1.2,1.9,m)
    out[i]=out[i]*(1-f)+r*f; return out
def kin(sex,coat='black',iris=None,n=450000,p={},clothes=(),box=None,seed=3,dens=1.,hboost=3.,mix=None,probe=False):
    rng=np.random.default_rng(seed); w=sex=='CreatorFemale'; K=COATS[coat]; G=settle(design(sex)); MV=moved(G,carry(G),mix) if mix else 0; te=teeth(G) if mix and mix.get('jawOpen') else []; jm=jawmove(G,None,mix) if te else None; F0=fields(G,sex); EAR,DENT,HOLE=ear_of(G,w); F0['bare']=np.maximum(F0['bare'],HOLE); F0['L']=F0['L']*np.minimum(*[.55+.45*ss(.2,2.4,cKDTree(EAR['loop']*[s_,1,1]).query(G['Y'])[0]) for s_ in(1,-1)]); G['Y']=over_eye(G,G['Y']+MV)+DENT; D=G['D']; T,A=G['T'],G['A']; c=G['c']*100; V0=D['body_co'].astype(float)*100; g=list(D['body_g']); W=D['body_w']; bh={q:x*100 for q,x in zip(D['bones'],D['bh'])}
    pr=preset(D,'body_',BUILD[sex]); hy,pad,t1=paws.hands(V0,W,g,bh,None); fy,pad2,t2=paws.feet(V0,A,bh,W,g); pad=np.maximum(pad,pad2)
    face=G['near']*ss(-11,-7,G['V'][:,2]); P0=V0+pr*(1-face[:,None])+(G['Y']-G['V'])+(hy-V0)+(fy-V0)+(paws.build(V0,W,g,bh,KIN,w)-V0); N=vnorm(P0,T)
    Fh=F0; d,L,bare=bodyfields(sex,D,P0,N,pad,c); q=ss(-19,-12,G['V'][:,2])*G['near']; q=np.maximum(q,ss(-15,-11,G['V'][:,2])); q1=q[:,None]
    d=unit(d*(1-q1)+Fh['d']*q1); L=L*(1-q)+Fh['L']*q; bare=np.maximum(bare*(1-q),Fh['bare']*G['near']); lift=(.10+.16*ss(.8,2.2,L))*(1-q)+Fh['lift']*q
    S_=poses(D,p); P,d=pose(P0,W,g,S_,d); N=vnorm(P,T); d=unit(d-(d*N).sum(1)[:,None]*N)
    gl=list(g); hw=np.zeros((1,len(gl))); hw[0,gl.index('head')]=1
    def hd(X,vec=None):   # things fixed to the head, given in the head's own cm
        X=np.asarray(X,float); s_=X.shape; X=X.reshape(-1,3)+c; Wq=np.repeat(hw,len(X),0)
        if vec is None: return pose(X,Wq,g,S_).reshape(s_)
        a,b=pose(X,Wq,g,S_,vec); return a,b
    # marks: small and full on head and limbs, big rings on the trunk
    tr=W[:,[i for i,x in enumerate(gl) if x.startswith(('spine','pelvis','belly','breast','butt'))]].sum(1); th=W[:,[i for i,x in enumerate(gl) if x.startswith(('thigh','upperarm','clav'))]].sum(1); fine=W[:,[i for i,x in enumerate(gl) if x.startswith(('hand','ball','foot')) or x[:-5] in paws.FN]].sum(1)
    hz=G['near']*ss(-12,-8,G['V'][:,2]); size=(1.15+1.35*tr+.55*th-.35*fine)*(1-hz)+hz*(.21+.05*ss(1,4,np.abs(G['V'][:,0]))+.30*ss(2,9,G['V'][:,1]))
    ci=centres(P0,size*(2.05+.65*hz),rng); size_=size[ci]*rng.uniform(.8,1.08,len(ci)); solid=np.clip(1-tr[ci]*1.6-th[ci]*.5,0,1)
    f0=ss(1.5,3.5,G['er']); hm=G['near']; V=G['V']
    pale=np.clip(hm*(np.exp(-((V[:,2]+8.0)/2.2)**2)*ss(3,-1,V[:,1])+.8*np.exp(-(((np.abs(V[:,0])-1.8)/1.5)**2+((V[:,2]+5.0)/1.1)**2))*(V[:,1]<0)+.7*np.exp(-((G['er']-1.6)/.45)**2)*(V[:,2]<-.4)),0,1)
    pale=np.maximum(pale,(1-hm*ss(-13,-10,V[:,2]))*np.maximum(tr*ss(.45,.95,-N[:,1])*np.exp(-(P0[:,0]/9)**2)*.8,0))
    ax_=np.abs(V[:,0]); y_=G['Y']
    tear=hm*np.exp(-((ax_-(1.75+.55*ss(-1.2,-5.0,V[:,2])))/.20)**2)*ss(-.7,-1.2,V[:,2])*ss(-5.2,-4.0,V[:,2])*(V[:,1]<0)      # from the inner corner of the eye to the mouth
    rim_=hm*np.exp(-((G['er']/G['S']['eye']*1.06-(1.0 if KIN!='fox' else .90))/(.16 if KIN!='fox' else .09))**2); rim_=rim_ if KIN!='fox' else hm*ss(.90,.70,G['er']/G['S']['eye']*1.06); pads=hm*np.exp(-(((ax_-1.9)/.85)**2+((V[:,2]+4.9)/.62)**2))*(V[:,1]<.4); dark=np.clip(np.maximum(tear*.8,rim_*.95)+.0*pads,0,1)
    if K['pattern']=='none': dark=np.maximum(dark,hm*.75*np.exp(-(((ax_-2.75)/.55)**2+((V[:,2]+4.7)/.8)**2))*(V[:,1]<1.2))
    if KIN=='wolf':   # pale cheeks, lips, chin, throat and brow dots; dark bridge, forehead, ruff tips and saddle
        vx,vy,vz=V.T; F_=hm*ss(-13,-9,vz); bridge=np.exp(-(ax_/1.25)**2)*ss(-6.2,-4.6,vz)*ss(3,-1,vy); fore=ss(1.0,3.0,vz)*np.exp(-(ax_/4.5)**2); sidec=ss(1.6,2.6,ax_)*np.exp(-((vz+5.2)/2.6)**2)*ss(7.5,4,vy); lips=ss(-4.7,-5.4,vz)*ss(3,1,vy); dots=np.exp(-(((ax_-2.2)/.75)**2+((vz-1.75)/.5)**2))*(vy<0)
        pale=np.where(hm&(vz>-11),np.clip(np.maximum.reduce([sidec*.9,lips,dots*.85])-bridge*.6,0,1),0)
        pale=np.maximum(pale,(1-F_)*np.maximum.reduce([tr*ss(.35,.95,-N[:,1])*np.exp(-(P0[:,0]/9)**2)*.9,np.exp(-((vz+13)/6)**2)*ss(0,.8,-N[:,1]),fine*.55,.5*ss(0,.9,-N[:,1])*(1-tr)*(vz<-20)]))
        back=(1-F_)*ss(.1,.9,N[:,1])*(tr+.5*th)
        dark=np.clip(np.maximum.reduce([F_*bridge*.75,F_*fore*.65,rim_*.95,back*.85,F_*ss(5,8,vy)*.7,(1-F_)*ss(-20,-14,vz)*ss(0,.7,N[:,1])*.8]),0,1)*(1-pale)
    if KIN=='fox':    # white lips, cheeks, chin, throat, chest and belly; black stockings to elbow and knee; a dark stripe from eye to nose
        vx,vy,vz=V.T; F_=hm*ss(-13,-9,vz); r_=(np.sin(vy*2.3+vz*1.7)+np.sin(vx*2.9-vz*1.1))*.18
        line=-1.9+.62*np.clip(vy+2,-3,12)*.35+r_                                                   # white below this line along muzzle and cheek
        lips=ss(line+.5,line-.6,vz)*ss(.7,1.7,ax_-.15*np.clip(vy,-3,0))+ss(-4.6,-5.2,vz); pale=np.where(hm&(vz>-11),np.clip(np.maximum(lips*ss(9.5,6.5,vy),.55*np.exp(-(((ax_-2.0)/.8)**2+((vz-1.9)/.45)**2))*(vy<0)),0,1),0)
        fr_=ss(.15,.75,-N[:,1]); pale=np.maximum(pale,(1-F_)*np.maximum.reduce([tr*fr_*ss(11.5,6.5,np.abs(P0[:,0])+r_*3),np.exp(-((vz+13)/7)**2)*ss(-.1,.6,-N[:,1])*ss(11,7.5,np.abs(P0[:,0])+r_*3)]))
        def low_(a,b_,names,u0,u1): 
            o=np.zeros(len(V0))
            for sd in('l','r'): t_,_,_=paws.seg(V0,bh[a+'_'+sd],bh[b_+'_'+sd]); ww=W[:,[i for i,x in enumerate(gl) if x.startswith(names) and x.endswith('_'+sd)]].sum(1); o=np.maximum(o,ww*ss(u0,u1,t_+r_*.25))
            return o
        sock=np.maximum.reduce([low_('lowerarm','hand',('lowerarm',),.10,.42),low_('calf','foot',('calf',),.15,.50),np.clip(fine*1.2,0,1),W[:,[i for i,x in enumerate(gl) if x.startswith(('hand','foot','ball'))]].sum(1).clip(0,1)])
        stripe=F_*np.exp(-((ax_-(1.55+.10*(vz+1.)))/.34)**2)*ss(-.9,-1.5,vz)*ss(-4.6,-3.6,vz)*ss(1.5,.2,vy); back=(1-F_)*ss(.3,.95,N[:,1])*tr*np.exp(-(P0[:,0]/7)**2)
        dark=np.clip(np.maximum.reduce([sock,stripe*.48,rim_*.95,back*.20]),0,1)*(1-pale*(1-stripe)); pale=pale*(1-stripe*.8)
    if probe: return dict(EAR=EAR,G=G,P0=P0,N=N,L=L,d=d,bare=bare,lift=lift,pad=pad,pale=pale,dark=dark,ci=ci,size=size_,solid=solid,hz=hz,V0=V0,W=W,g=gl,bh=bh,T=T,Fh=Fh)
    S={}
    def add(n_,v,f,**kw):
        S[n_+'_v']=np.asarray(v)/100; a=np.empty(len(f),object); a[:]=[tuple(q) for q in f]; S[n_+'_f']=a
        for q,z in kw.items(): S[n_+'_'+q]=z
    # bare skin and what shows between the hairs
    vc=animalface(paint(P0,P0[ci],size_,coat,rng,solid,pale,dark),G['Xfull'],hz,K,coat)*(.6+.25*pale)[:,None]; sk=np.array(K['skin']); bb=ss(.3,.8,bare)[:,None]; col=vc*(1-bb)+sk*bb; pd=(pad*(bare>.4))[:,None]; col=col*(1-pd*.7)+pd*.7*sk*1.25
    nm=(Fh['nose']*hm)[:,None]; col=col*(1-nm)+nm*np.array(K['nose']); vis=G['vis']; inn=(vis<.10)&(np.abs(V[:,0])<4)&(V[:,2]<-4.6)&hm; col[inn]=[.03,.013,.013]; ns=np.clip(G['nostril']*1.6,0,1); ns=np.maximum(ns,(vis<.12)*(nm[:,0]>.2))[:,None]*hm[:,None]; col=col*(1-ns)+.002*ns
    lid_=lidedge(G)[:,None]; col=col*(1-lid_)+lid_*(.35*np.array(K['nose']) if KIN!='panther' else .10*np.array(K['nose'])+.004)
    rough=np.where(nm[:,0]>.4,.34,.55)*(1-lid_[:,0])+.62*lid_[:,0]
    # clothes
    cov=[]; mats={}; done=[]
    for i,(name,tx,kw) in enumerate(clothes[::-1]):
        Z=np.load(f'g_{sex}_{name}.npz'); v=Z['m0_co'].astype(float)*100+preset(Z,'m0_',BUILD[sex]); FF=faces(Z,'m0'); gt=tri(FF); v0=v; v=pose(v,Z['m0_w'],Z['m0_g'],S_); gn=vnorm(v,gt)
        tb=cKDTree(P); dd,j=tb.query(v); push=np.maximum(.35-((v-P[j])*N[j]).sum(1),0); v=v+N[j]*np.minimum(push,1.2)[:,None]
        for vo,no in done:   # what is worn over something else lies outside it
            dd,j=cKDTree(vo).query(v); push=np.where(dd<3,np.clip(.35-((v-vo[j])*no[j]).sum(1),0,2.),0); v=v+no[j]*push[:,None]
        done.append((v,vnorm(v,gt)))
        uv_=Z['m0_uv']
        if w and name=='JeansClassic':
            low=v[:,2].max()-6.5; stay=[v[list(f),2].max()<low for f in FF]; uv_=uv_[np.repeat(stay,[len(f) for f in FF])]; FF=[f for f,q_ in zip(FF,stay) if q_]
        add('cl%d'%i,v,FF,uv=uv_); mats['cl%d'%i]=dict(tex=tx[0],nrm=tx[1],rough=.85,thick=kw.get('thick',.0012),**kw)
        kk,bb_=sample(v,gt,24000,rng); cov.append((v[gt[kk]]*bb_[...,None]).sum(1))
    hid=np.zeros(len(P),bool)
    if cov:
        pc=np.vstack(cov); tc=cKDTree(pc); dq,j=tc.query(P,k=6); v=pc[j]-P[:,None]; up=(v*N[:,None]).sum(2); side=np.linalg.norm(v-up[...,None]*N[:,None],axis=2); hid=((side<.75)&(up>-.9)&(up<4)).any(1)
        zt=bh['pelvis'][2]; hid|=(P0[:,2]<zt+(9 if w else -3))&(P0[:,2]>zt-34)&(np.abs(P0[:,0])<24)
        # islands under the cloth count as under it
        vi=np.where(~hid)[0]; nc,lb=sp.csgraph.connected_components(A[vi][:,vi],False); cnt=np.bincount(lb); hid[vi[(cnt[lb]<150)&(G['V'][vi,2]<-14)&(P0[vi,2]>14)&(w|(np.abs(P0[vi,2]-zt-9)>7)|(np.abs(P0[vi,0])>22))]]=True
        deep=hid.copy()
        for _ in range(2): deep=deep&~((A@(~deep).astype(float))>0)
    keepv=~deep if cov else ~hid
    if box is not None: lo,hi=np.array(box)*100.; keepv&=((P>lo)&(P<hi)).all(1)
    t=T[keepv[T].all(1)]; Fd=dict(L=L,d=d,N=N,bare=bare,lift=lift,w=1+hboost*hz); C,Lr,k_,b_=grow_fur(P,t,Fd,int(n*dens),rng)
    if cov:   # a hair goes only where cloth lies right on top of its root
        rn=(N[t[k_]]*b_[...,None]).sum(1); rp=C[:,0]; dq,j=tc.query(rp,k=4); v=pc[j]-rp[:,None]; up=(v*rn[:,None]).sum(2); side=np.linalg.norm(v-up[...,None]*rn[:,None],axis=2); ok=~((side<.3)&(up>-.6)&(up<3.5)).any(1); C,Lr,k_,b_=C[ok],Lr[ok],k_[ok],b_[ok]
    r0=(P0[t[k_]]*b_[...,None]).sum(1); li=(pale[t[k_]]*b_).sum(1); CC=[C]; cl=paint(r0,P0[ci],size_,coat,rng,solid,li,(dark[t[k_]]*b_).sum(1)); Xh=(G['Xfull'][t[k_]]*b_[...,None]).sum(1); hf=(hz[t[k_]]*b_).sum(1); cl=animalface(cl,Xh,hf,K,coat); BB=[cl*rng.lognormal(0,.16,(len(C),1))]; WW=[np.clip((Lr/.5)**.35,.7,1.6)]
    # like the game: skin under clothes is not drawn at all
    FB=G['F']
    if clothes: FB=[f for f in FB if not deep[f].any()]
    add('body',P,FB,c=col,r=rough,b=1-.9*G['near']*ss(1.5,1.2,G['er'])); inhead=box is None or (c[2]>lo[2] and c[2]<hi[2])
    # tail
    if box is None or p.get('showtail'):
        bend=p.get('tail') or dict(yaw=([0,.3,.6,1],[0,12,50,75]),pitch=([0,.12,.45,.7,.88,1],[-35,-68,-62,-25,20,50])); ln,ra,rb=(50,1.5,.7) if KIN=='wolf' else (76 if w else 82,1.6,.9) if KIN=='fox' else (92,2.1,1.55) if w else (96,2.5,1.9); tp,tf,td,tn,tt=tail(D,ln,ra,rb,bend if KIN=='panther' else dict(yaw=([0,.4,1],[0,10,25]),pitch=([0,.15,.6,1],[-30,-66,-62,-30])) if KIN=='wolf' else dict(yaw=([0,.4,1],[0,14,34]),pitch=([0,.12,.5,.8,1],[-28,-62,-52,-22,8]))); add('tail',tp,tf,c=np.ones((len(tp),1))*np.array(K['base'])*.6)
        tf_=dict(L=np.interp(tt,[0,.1,.6,.95,1],[1.4,4.5,9.5,8.0,6.0] if KIN=='wolf' else [1.4,6.0,11.0,10.5,7.0] if KIN=='fox' else [.5,.7,1.0,1.25,1.1])*(1 if w else 1.35 if KIN=='panther' else 1.12),d=td,N=tn,bare=np.zeros(len(tp)),lift=np.interp(tt,[0,.15,.45,.75,.92,1],[.10,.55,1.05,.75,.30,.05]) if KIN=='wolf' else np.interp(tt,[0,.15,.45,.78,.93,1],[.10,.60,.95,.85,.35,.05]) if KIN=='fox' else .22*np.ones(len(tp))); c3,l3,k3,b3=grow_fur(tp,tri(tf),tf_,int(n*dens*.12),rng); CC.append(c3)
        rt=np.c_[(tt[tri(tf)[k3]]*b3).sum(1)*ln,np.zeros((len(c3),2))]; bands=ss(.45,.6,np.sin(rt[:,0]*1.05)*.5+.5+.15*rng.normal(size=len(rt)))*ss(35,60,rt[:,0]); bands=np.maximum(bands,ss(ln*.93,ln*.96,rt[:,0])); ti=centres(tp,np.full(len(tp),2.6),rng); tq=(tp[tri(tf)[k3]]*b3[...,None]).sum(1)
        cb=paint(tq,tp[ti],np.full(len(ti),1.05),coat,rng,np.ones(len(ti)),np.zeros(len(tq))); bd=bands[:,None]*(K['pattern']!='none')*(1 if K['pattern']=='rosette' else 0); cb=paint(tq,tp[ti],np.full(len(ti),1.05),coat,rng,np.ones(len(ti)),np.zeros(len(tq)),np.clip(ss(ln*.72,ln*.92,rt[:,0])+.35*ss(-.2,.9,(tn[tri(tf)[k3]]*b3[...,None]).sum(1)[:,1]),0,1)) if K['pattern']=='wolf' else foxtail(cb,K,rt[:,0]/ln,(tn[tri(tf)[k3]]*b3[...,None]).sum(1)[:,1],rng) if KIN=='fox' else cb; BB.append((cb*(1-bd)+bd*np.array(K['spot']))*rng.lognormal(0,.22,(len(c3),1))); WW.append(np.full(len(c3),1.15))
    if inhead:
        for i,((v,f,cc),(v2,f2)) in enumerate(eyeset(G,iris or IRIS[coat])): add('eye%d'%i,hd(v),f,c=cc); add('dome%d'%i,hd(v2),f2)
        for i,q_ in enumerate(te): add('t%d'%i,hd(jm(q_['p']) if q_['low'] else q_['p']),q_['f'].tolist(),c=np.ones((len(q_['p']),1))*np.array(dict(tooth=(.72,.66,.52),gum=(.20,.07,.07),tongue=(.42,.13,.13))[q_['kind']]))
        Q,EF,out,vv,aa,up,can_=[EAR[k] for k in('Q','F','out','v','a','up','canal')]
        for s_ in(1,-1):
            q_,f=(Q,EF) if s_>0 else other(Q,EF); et=tri(f); u=up*[s_,1,1]; en=vnorm(q_,et); en*=np.where((en[:,1]>0)==(out>.5),1,-1)[:,None]*1.; ed=unit(np.ones((len(q_),1))*u); ed=unit(ed-(ed*en).sum(1)[:,None]*en); inw=unit(ed*.7+unit(np.array([-s_*.35,-.35,.9]))*.6)
            spot=np.exp(-(aa/.5)**2-((vv-.5)/.2)**2)*(coat!='black' and KIN=='panther'); ec_=(np.array(K['spot']) if KIN!='wolf' else .45*np.array(K['spot'])+.55*np.array(K['warm']))*(1-spot[:,None])+spot[:,None]*np.array(K['pale']); qp,en=hd(q_,en); _,ed=hd(q_,ed); ok_=np.where((HOLE==0)&G['near'])[0]; ni=ok_[cKDTree(P[ok_]).query(qp,k=4)[1]]; low_=ss(*((.42,.10) if KIN!='fox' else (.60,.25)),vv)[:,None]; ec_=ec_*(1-low_)+low_*vc[ni].mean(1)/.6; fr_=((EAR['front']>0)&(out>.5))[:,None]; ed=np.where(fr_,unit(d[ni].mean(1)-(d[ni].mean(1)*en).sum(1)[:,None]*en),ed); _,inw=hd(q_,inw)
            add('ear%d'%(s_>0),qp,f,c=np.where(out[:,None]>.5,ec_,(np.array(K['skin'])*1.6+[.03,.012,.01])*(1-.30*ss(.55,.08,vv))[:,None]*(1-.985*can_[:,None])))
            rim=ss(.75,1.0,np.maximum(np.abs(aa),vv)); fo=dict(w=1+3.*fr_[:,0],L=np.where(fr_[:,0],np.clip(L[ni].mean(1),.35,.9),.36+.15*rim-.10*vv),d=ed,N=en,bare=np.where(out>.5,0,1.),lift=.08*np.ones(len(q_))); m_=int(max(n*dens*.05,9000)); c1,l1,k1,b1=grow_fur(qp,et,fo,m_,rng); CC.append(c1); BB.append((ec_[et[k1]]*b1[...,None]).sum(1)*rng.lognormal(0,.22,(len(c1),1))); WW.append(np.ones(len(c1)))
            fi=dict(L=(1.3+2.2*np.abs(aa)**2*(1-vv))*(1-.72*vv),d=inw,N=en,bare=np.where((out<.5)&(EAR['front']<.5),np.maximum(np.clip(.36-.62*np.abs(aa)-.15*(1-vv),0,.45),ss(.15,.5,can_)),1.),lift=.30*np.ones(len(q_))); c2,l2,_,_=grow_fur(qp,et,fi,int(m_*.8),rng,clump=.6); CC.append(c2); BB.append((np.array([.10,.08,.068]) if coat=='black' else np.array(K['pale']))*rng.lognormal(0,.25,(len(c2),1))); WW.append(np.full(len(c2),1.2))
        S['wh_p']=hd(whiskers(G,rng,w))/100; S['wh_c']=np.ones((len(S['wh_p']),3))*.6
    cp_,cf=paws.claws(t1+t2); own=[f'{q_}_{sd}' for q_,sd in [(x[3],x[4]) for x in t1+t2]]; cw=np.zeros((len(cp_),len(gl))); per=len(cp_)//len(t1+t2)
    for i,x in enumerate(t1+t2): cw[i*per:(i+1)*per,gl.index(('ball_' if x[3].startswith('toe') else x[3]+'_03_')+x[4])]=1
    add('claw',pose(cp_,cw,g,S_),cf,c=np.ones((len(cp_),1))*np.array([.035,.028,.024] if coat in('black',) else [.16,.12,.09]))
    S['fur_p']=np.vstack(CC)/100; S['fur_c']=np.vstack(BB); S['fur_w']=np.concatenate(WW)*np.where(S['fur_p'][:,0,2]*100>c[2]-9,.72,1); print(sex,'hairs',len(S['fur_p']),'verts under cloth',hid.sum())
    return S,mats,hd([[0,0,0]])[0]/100
def foxtail(c,K,t,up,rng):
    "darker hairs along the top, a dark band and then the white tip"
    n=len(c); d=.16*ss(-.2,.9,up)+.30*np.exp(-((t-.72)/.07)**2)+.15*np.exp(-((t-.12)/.05)**2); k=(rng.random(n)<d)[:,None]*.85; c=c*(1-k)+k*np.array(K['spot']); m=(rng.random(n)<ss(.76,.84,t+.03*rng.normal(size=n)))[:,None]; return np.where(m,np.array(FOXTIP.get(tuple(K['base']),K['pale'])),c)
FOXTIP={(.030,.028,.028):(.72,.71,.70)}     # a silver fox's tail ends white too
def lidedge(G): return G['near']*ss(.86,.73,G['er']/G['S']['eye']*1.06)*(np.abs(G['V'][:,2])<2.5)
def ear_of(G,w):
    "the kin's left ear on this head, how the skull opens under both, and where its fur stops"
    E=np.array(G['A'].tocoo().nonzero()).T; use=(G['near']&(G['V'][:,2]>-3)&(G['ear']==0)&~G['ins'])
    return seated(KIN,w,G['Y'],G['T'],vnorm(G['Y'],G['T']),use,E[E[:,0]<E[:,1]])
def whiskers(G,rng,w):
    Y=G['Y']; out=[]; t=cKDTree(Y)
    for s_ in(1,-1):
        for r_ in range(4):
            for j in range(5):
                z_=np.array([(1.35+.42*j)*s_,G['ny']+.4+.35*j,G['nz']-1.15-.32*r_]); p0=Y[t.query(z_)[1]]; ln=rng.uniform(4.5,8.5)*(.7 if w else 1)*(1 if KIN=='panther' else .55 if KIN=='wolf' else .75); d0=unit(np.array([s_*1.0,-.32+.18*j,.12-.16*r_+rng.normal(0,.05)])); tt=np.linspace(0,1,6)[:,None]; out.append(p0+d0*ln*tt+np.array([0,.25,-.55])*ln*.35*tt**2)
        for j in range(4):
            i=t.query([s_*(3.2+.35*j),-2.2,2.0])[1]; ln=rng.uniform(2.5,4.); tt=np.linspace(0,1,6)[:,None]; out.append(Y[i]+unit(np.array([s_*(.5+.15*j),-.55,.75]))*ln*tt+np.array([0,.5,-.1])*ln*.4*tt**2)
    return np.array(out)
U_='/mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/'
WEAR={'CreatorFemale':[('Tank',(U_+'CreatorFemale/Garments/Tank/Tank.fbm/Tank_Top_01.png',U_+'CreatorFemale/Garments/Tank/Tank.fbm/Tank_Top_01_NRM.png'),dict(tint=(.30,.33,.30))),('JeansClassic',(U_+'CreatorFemale/Garments/JeansClassic/JeansClassic.fbm/tightjeans.png',U_+'CreatorFemale/Garments/JeansClassic/JeansClassic.fbm/tightjeans_normals.png'),{})],
      'CreatorMale':[('Tank',(U_+'CreatorMale/Garments/Tank/Tank.fbm/toptex1.png',None),dict(tint=(.42,.40,.36))),('PantsCargo',(U_+'CreatorMale/Garments/PantsCargo/PantsCargo.fbm/cargo_pants_diff.png',U_+'CreatorMale/Garments/PantsCargo/PantsCargo.fbm/cargo_pants_norm.png'),{})]}
POSE={'CreatorFemale':dict(arm_l=14,arm_r=20,turn=-14,nod=2,tip=4,elbow_l=-10,swing_l=4),'CreatorMale':dict(arm_l=10,arm_r=12,turn=12,nod=3,elbow_r=-12)}
MIX.update(soft=dict(mouthSmileLeft=.42,mouthSmileRight=.42,cheekSquintLeft=.3,cheekSquintRight=.3,browInnerUp=.35))
def job(name,sex,coat,what,views,spp=40,mix='rest',res=None,iris=None):
    "write one picture's scene: what = full, bust, hand or foot"
    sex={'f':'CreatorFemale','m':'CreatorMale'}[sex]; q=dict(p=dict(POSE[sex]),clothes=WEAR[sex],coat=coat,mix=MIX[mix],iris=iris); w=sex=='CreatorFemale'
    if what=='full': S,m,e=kin(sex,n=700000,**q); V_=dict(front=(18,2),back=(160,4)); J=dict(at=[0,.05,.80 if w else .88],dist=4.6,lens=70,res=[640,1000],hair=dict(fur=dict(rad=.00020),wh=dict(rad=.0003)))
    elif what=='bust': S,m,e=kin(sex,n=520000,box=[[-.45,-.6,1.02],[.45,.6,2.2]],**q); V_=dict(eye=(12,0,.30,(e[0]+.036,e[1]-.02,e[2]+.002)),eyel=(-14,0,.30,(e[0]-.036,e[1]-.02,e[2]+.002)),ear3=(48,12,.34,(e[0]+.06,e[1]+.045,e[2]+.055)),ear2=(22,-4,.30,(e[0]+.06,e[1]+.045,e[2]+.055)),ear=(-6,8,.42,(e[0]+.055,e[1]+.03,e[2]+.06)),front=(-14,2),q=(38,4),side=(80,3),face=(20,1,.80,(e[0],e[1]+.02,e[2]-.025)),face2=(-32,1,.80,(e[0],e[1]+.02,e[2]-.025))); J=dict(catch=.27,at=[0,e[1]+.03,e[2]-.07],dist=1.35,lens=85,res=[800,900],hair=dict(fur=dict(rad=.000075),wh=dict(rad=.00012,rough=.2)))
    elif what=='hand': S,m,e=kin(sex,n=160000,box=[[.25,-.6,.6],[.75,.3,1.15]],**q); c_=S['body_v'][np.array(sorted({i for f in S['body_f'] for i in f}))]; c_=c_[c_[:,0]>c_[:,0].max()-.14].mean(0); V_=dict(back=(75,35),palm=(-75,-10)); J=dict(at=list(map(float,c_)),dist=.72,lens=85,res=[700,700],hair=dict(fur=dict(rad=.00006)))
    else: S,m,e=kin(sex,n=160000,box=[[0,-.6,-.1],[.4,.3,.3]],**q); V_=dict(foot=(25,28)); J=dict(at=[.17,-.12,.05],dist=.85,lens=85,res=[700,700],hair=dict(fur=dict(rad=.00006)))
    if what=='bust':
        for k_,q_,sx in(('eye','eye0',.05),('eyel','eye1',-.05)): o_=S[q_+'_v'].mean(0); V_[k_]=V_[k_][:3]+((o_[0]+sx*.10,o_[1],o_[2]),)
    np.savez(name+'_s.npz',**S); ms=dict(body=dict(bump=900,sub=2),eye0=dict(rough=.7,spec=0),eye1=dict(rough=.7,spec=0),dome0=dict(glass=1),dome1=dict(glass=1),ear0=dict(rough=.6,sub=1),ear1=dict(rough=.6,sub=1),claw=dict(rough=.3),tail=dict(rough=.6),**m,**{'t%d'%i:dict(rough=.22) for i in range(60)}); ms={k:x for k,x in ms.items() if k+'_v' in S}
    if res: J['res']=res
    J.update(npz=name+'_s.npz',out=name,spp=spp,exp=.15,light=1.1,hdri='hdr/mossy_forest.hdr',hs=.85,hrot=165 if views.startswith('face2') else 0,ground=what in('full','foot'),meshes=ms,views={k:V_[k] for k in views.split(',')}); json.dump(J,open(name+'.json','w'))
if __name__=='__main__':
    a=sys.argv[1:]; job(a[0],a[1],a[2],a[3],a[4],int(a[5]),a[6] if len(a)>6 else 'rest')
