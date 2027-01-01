"""The lizard-kin's files for the game (docs/design/kin.md, Lizard-kin): the same record as shapes.py and parts.py write for the furred
kin, but scales instead of fur. The pawn's own body stays as it is; the head goes on to the agama (lizd.py), toes and fingers get claws.
Writes kin_lizard_<sex>.npz, T_KinLizardCoat.png (the colour masks, as parts.py), T_KinLizardFur_<sex>.png (RG which way the scales lie,
B bare, A whose colour bare skin has) and T_KinLizardScales_<sex>.png (R a number of each scale's own, G its height in 2 mm, B its light).
Holds shapes taken from the scan: stays out of Git.    KIN=lizard|snake python3 lizard.py <folder> [CreatorFemale|CreatorMale] [size of the scale sheet]"""
import numba,os,sys,frill; sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","makehuman")); import head_only; os.environ.setdefault("KIN","lizard")
from face import *
SNAKE=KIN=='snake'; NAME=KIN.capitalize()      # KIN=snake: the Serpentrix (python's head and its own scales and head plates, broad belly plates, no crest)
from paws import FN,claws
HUMAN=os.environ.get('FACE')=='human'      # the face close to a person's (lizh.py) in place of the scan's
NAME='Skink' if HUMAN else 'Lizard'        # in the files' and the game's names (KinArt.h)
if HUMAN: from lizh import design; SHARE={}
from parts_raster import raster,spread
from PIL import Image
unit=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)
# ---- soft noise in space
@numba.njit(parallel=True,fastmath=True,cache=True)
def _noise(q,r):
    o=np.empty(len(q),np.float32)
    for n in numba.prange(len(q)):
        i=np.floor(q[n,0]); j=np.floor(q[n,1]); k=np.floor(q[n,2]); x=q[n,0]-i; y=q[n,1]-j; z=q[n,2]-k; x=x*x*(3-2*x); y=y*y*(3-2*y); z=z*z*(3-2*z); v=0.
        for a in range(2):
            for b in range(2):
                for c in range(2): v+=r[((np.int64(i)+a)*73856093^(np.int64(j)+b)*19349663^(np.int64(k)+c)*83492791)&65535]*(x if a else 1-x)*(y if b else 1-y)*(z if c else 1-z)
        o[n]=v
    return o
def noise(P,size,seed=0): return _noise(np.ascontiguousarray(P,'f8')/size,np.random.default_rng(seed).random(65536).astype('f4'))
# ---- hands and feet: the pawn's own, slimmer at the tips, with claws
def fingers(V,W,g,B):
    Y=V.copy(); tips=[]
    for sd in('l','r'):
        for f in FN:
            n=[f'{f}_0{i}_{sd}' for i in(1,2,3)]; w=W[:,[g.index(q) for q in n if q in g]].sum(1); i=np.where(w>.5)[0]; p2,p3=B[n[1]],B[n[2]]; d=unit(p3-p2); s=(V[i]-p3)@d; L=s.max(); k=i[s>-.2*L]; c=V[k].mean(0); c=p3+((c-p3)@d)*d+((c-p3)-((c-p3)@d)*d)
            up=-unit(np.cross(B['middle_01_'+sd]-B['hand_'+sd],B['pinky_01_'+sd]-B['index_01_'+sd])); up=up if up[2]>0 else -up
            if f=='thumb': up=unit(unit(p3-B['index_02_'+sd])+.55*up)
            up=unit(up-(up@d)*d); q=V[k]-c; t=((V[k]-p3)@d)/L; r=q-np.outer(q@d,d); taper=1-.16*ss(.35,1.,t); Y[k]+=r*(taper-1)[:,None]*w[k][:,None]; R=np.percentile(np.linalg.norm(r[np.abs(t-.6)<.3],axis=1),60)*.95; tips.append((c+d*((p3-c)@d+L*.97),d,up,f,sd,R))
    return Y,tips
def toes(V,A,B,W,g):
    Y=V.copy(); tips=[]
    for sd,sg in(('l',1),('r',-1)):
        ft=np.where((V[:,2]<12)&(V[:,0]*sg>0)&(W[:,[g.index('foot_'+sd),g.index('ball_'+sd)]].sum(1)>.05))[0]; P=V[ft]; ball=B['ball_'+sd]; an=B['foot_'+sd]; d=unit((ball-an)*[1,1,0]); x=np.array([-d[1],d[0],0]); x=x if x[0]*sg>0 else -x; u=(P-ball)@d; v=(P-ball)@x; As=A[ft][:,ft]; best=None
        for sk in(.2,.3,.4,.5):
            for cut in np.arange(0,6,.25):
                m=u+sk*v>cut; n,l=sp.csgraph.connected_components(As[m][:,m],False); c=np.bincount(l) if m.any() else []; big=[i for i in range(n) if c[i]>25]
                if len(big)==5 and(best is None or m.sum()>best[0]): best=(m.sum(),m,l,big)
        _,m,l,big=best; idx=np.where(m)[0]; T_=sorted([idx[l==b] for b in big],key=lambda t:v[t].mean()); D=np.zeros((len(ft),3)); W5=v[u>-3].max()-v[u>-3].min()
        for i,t in enumerate(T_):      # longer, a little apart, strong at the last joint
            s=(u[t]-u[t].min())/np.ptp(u[t]); k=ss(0,.35,s)[:,None]; add=0. if SNAKE else [1.0,1.5,1.7,1.6,1.3][i]*W5/10; sp_=0. if SNAKE else (i-1.6)*.20*W5/10; mid=P[t].mean(0); D[t]+=d*(add*s)[:,None]+x*(sp_*s)[:,None]
            e=P[t][s>.72]+D[t][s>.72]; c=(e.max(0)+e.min(0))/2; R=np.ptp(e@x)/2; top=e[:,2].max(); end=(e@d).max(); up=np.array([0,0,1.]); q=c+d*(end-c@d-.10)
            q[2]=top-R*.62; tips.append((q,unit(d+x*sp_*.12-up*.10),up,'toe%d'%i,sd,R*.92))
        Y[ft]+=D
    return Y,tips
def rooted(C,n,P,N,deep=.07,k=10):
    "every claw's root lies under the skin all round: a claw that stands off is moved in as one"
    t=cKDTree(P); C=C.copy(); m=len(C)//n
    for i in range(0,len(C),m):
        for _ in range(12):
            d,j=t.query(C[i:i+k],k=4); w=1/(d+.02); w/=w.sum(1)[:,None]; out=(((C[i:i+k,None]-P[j])*N[j]).sum(2)*w).sum(1); b=out.argmax()
            if out[b]<=-deep: break
            C[i:i+m]-=unit(N[j[b]].mean(0))*min(out[b]+deep,.15)
    return C
# ---- teeth: a row of small three-sided ones on each jaw, set by where the lips meet
def teeth_of(G):
    lo,up=G['seal']; Y=G['Y']; q=Y[up]; o=np.argsort(q[:,0]); w=G['S']['wide']; m=1.12 if w>.95 else 1.; L=q[o]; from scipy.interpolate import UnivariateSpline as U; ang=np.arctan2(L[:,0],-(L[:,1]-L[:,1].max()-1)); o=np.argsort(ang); L=L[o]; a_=ang[o]; a_=a_+np.arange(len(a_))*1e-6; at=np.linspace(a_[2],a_[-3],240); C=np.stack([U(a_,L[:,k],s=len(L)*.004)(at) for k in range(3)],1); C[:,0]=(C[:,0]-C[::-1,0])/2; C[:,1:]=(C[:,1:]+C[::-1,1:])/2
    if SNAKE: return fangs(G,C,m)
    out=[]
    for low in(0,1):
        t=unit(np.gradient(C,axis=0)*[1,1,0]); n=np.stack([-t[:,1],t[:,0],t[:,0]*0],1); n*=np.where((n*(np.array([0,C[:,1].max()-1.5,0])-C)).sum(1)<0,-1,1)[:,None]; R=C+n*(.55+.42*low)+[0,0,-.16 if low else .26]; R[:,1]=np.maximum(R[:,1],Y[up,1].min()+.62+.30*low); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(R,axis=0),axis=1))]; P=[];F=[];c=[];k=0; N=int(s[-1]/(.34*m)); N+=N%2^low
        g=np.linspace(0,2*np.pi,8,endpoint=False)
        for i in range(0,240,3):       # the gum
            up_=np.array([0,0,1.]); P+=[R[i]+n[i]*np.cos(a)*.24+up_*np.sin(a)*.19 for a in g]; c+=[(.30,.10,.10)]*8
        r_=len(range(0,240,3)); F+=[(i*8+j,i*8+(j+1)%8,(i+1)*8+(j+1)%8,(i+1)*8+j) for i in range(r_-1) for j in range(8)]; k=len(P); sg=1 if low else -1; rng=np.random.default_rng(4+low)
        for x in np.linspace(.02,.98,N)*s[-1]:
            p=np.array([np.interp(x,s,R[:,a]) for a in range(3)]); tt=unit(np.array([np.interp(x,s,t[:,a]) for a in range(3)])); nn=unit(np.array([np.interp(x,s,n[:,a]) for a in range(3)])); f=np.exp(-((abs(x/s[-1]-.5)-.045)/.03)**2); h=(.30+.26*f-.08*low+rng.uniform(-.03,.03))*m; r=(.135+.03*f)*m; b0=len(P)
            for j,(z,q) in enumerate(((.0,1.),(.35,.92),(.7,.52),(1.,.07))): P+=[p+np.array([0,0,sg*(.12+h*z)])+tt*np.cos(a)*r*q+nn*(np.sin(a)*r*q*.7+.10*z*z) for a in g[::2]]; c+=[tuple(np.array((.60,.52,.38))*(.62+.38*z))]*4
            F+=[(b0+i*4+j,b0+i*4+(j+1)%4,b0+(i+1)*4+(j+1)%4,b0+(i+1)*4+j) for i in range(3) for j in range(4)]
        P=within(G,np.array(P),[8]*r_+[16]*N); out.append(dict(p=P,f=tri(F),low=bool(low),groups=[8]*r_+[16]*N,kind='tooth',c=np.array(c)))
    return out
def fangs(G,C,m):
    "a python's: thin needles that lean back, longest in front, and a pair of fangs that lie folded along the roof of the mouth until it opens"
    out=[]; Y=G['Y']; lo,up=G['seal']; g=np.linspace(0,2*np.pi,8,endpoint=False); up_=np.array([0,0,1.])
    for low in(0,1):
        t=unit(np.gradient(C,axis=0)*[1,1,0]); n=np.stack([-t[:,1],t[:,0],t[:,0]*0],1); n*=np.where((n*(np.array([0,C[:,1].max()-1.5,0])-C)).sum(1)<0,-1,1)[:,None]; R=C+n*(.62+.36*low)+[0,0,-.10 if low else .22]; R[:,1]=np.maximum(R[:,1],Y[up,1].min()+.68+.28*low); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(R,axis=0),axis=1))]; P=[];F=[];c=[]; sg=1 if low else -1; rng=np.random.default_rng(14+low); gr=[]
        for i in range(0,240,3): P+=[R[i]+n[i]*np.cos(a)*.30+up_*np.sin(a)*.20 for a in g]; c+=[(.36,.13,.13)]*8; gr.append(8)
        r_=len(gr); F+=[(i*8+j,i*8+(j+1)%8,(i+1)*8+(j+1)%8,(i+1)*8+j) for i in range(r_-1) for j in range(8)]; N=int(s[-1]/(.62*m)); N+=N%2^low
        def one(p,ax,back,L,r,rings=7):
            b=len(P); x=unit(np.cross(ax,back)); q=unit(np.cross(x,ax))
            for j in range(rings):
                z=j/(rings-1); at=p+ax*L*(z-.10*z*z)+back*L*.42*z*z; w=r*(1-z)**.62+.006; P.extend([at+x*np.cos(a)*w+q*np.sin(a)*w for a in g[::2]]); c.extend([tuple(np.array((.74,.68,.55))*(.55+.45*min(1,z*2.2)))]*4)
            F.extend([(b+i*4+j,b+i*4+(j+1)%4,b+(i+1)*4+(j+1)%4,b+(i+1)*4+j) for i in range(rings-1) for j in range(4)]); gr.append(rings*4)
        for x in np.linspace(.03,.97,N)*s[-1]:
            f=abs(x/s[-1]-.5)*2; p=np.array([np.interp(x,s,R[:,a]) for a in range(3)]); one(p+[0,0,sg*.10],np.array([0,0,1.])*sg,np.array([0,1.,0]),(.62-.30*f)*m*rng.uniform(.85,1.1),.085*m)
        P=within(G,np.array(P),gr); out.append(dict(p=P,f=tri(F),low=bool(low),groups=gr,kind='tooth',c=np.array(c)))
    P=[];F=[];c=[];op=[]; q=Y[up][np.argsort(np.abs(Y[up][:,0]))]; a=np.abs(q[:,0]); f0=np.where((a>1.2*m)&(a<2.0*m))[0]; b=q[f0].mean(0); gr=[]
    for sd in(1,-1):
        root=np.array([sd*np.abs(q[f0,0]).mean()*.86,b[1]+.95,b[2]+.42]); L=1.75*m
        for shut in(True,False):
            ax=unit(np.array([0,.985,-.10])) if shut else unit(np.array([0,-.10,-1.])); bk=np.array([0,0,1.]) if shut else np.array([0,1.,0]); x=np.array([1.,0,0]); o=unit(np.cross(x,ax)); T=[]
            for j in range(11):
                z=j/10; at=root+ax*L*(z-.06*z*z)+bk*L*.20*z*z*(.4 if shut else 1); w=.135*m*(1-z)**.6+.007; sheath=.20*m*np.exp(-(z/.26)**4); T+=[at+x*np.cos(u)*(w+sheath)+o*np.sin(u)*(w+sheath) for u in g]
                if shut: e=np.exp(-(z/.26)**4); c+=[tuple(np.array((.78,.73,.60))*(1-e)+np.array((.42,.15,.15))*e)]*8
            if shut: k=len(P); P+=T; F+=[(k+i*8+j,k+i*8+(j+1)%8,k+(i+1)*8+(j+1)%8,k+(i+1)*8+j) for i in range(10) for j in range(8)]
            else: op+=T
        gr.append(88)
    s0=np.array(P); P=within(G,s0,gr); out.append(dict(p=P,f=tri(F),low=False,groups=gr,kind='fang',c=np.array(c),open=np.array(op)+(P-s0)-P)); return out
def within(G,P,groups,least=.30):
    "nothing of the mouth pokes through the closed lips: each tooth and piece of gum moves inwards as one until it is under the skin"
    Y=G['Y']; q=np.where(G['near']&(G['vis']>.25)&(Y[:,2]<G['nz']+2))[0]; N=vnorm(Y,G['T'])[q]; t=cKDTree(Y[q]); P=P.copy(); i=0; mid=np.array([0,G['ny']+4.5,0])
    for n in groups:
        for _ in range(8):
            p=P[i:i+n]; d,j=t.query(p,k=6); out=(((p[:,None]-Y[q][j])*N[j]).sum(2)).max(1).max()+least
            if out<=0: break
            v=(mid-p.mean(0))*[1,1,0]; P[i:i+n]+=v/np.linalg.norm(v)*min(out,.25)
        i+=n
    return P
# ---- where on the body: how large the scales are, how high, which way they lie, what colour
def zones(sex,G,P,N,tw):
    """P the shaped body (cm), N its normals. la, lc: half a scale along and across (cm); h: height (cm); keel; d: which way they lie"""
    D=G['D']; W=D['body_w']; g=list(D['body_g']); bn=list(D['bones']); B={b:p*100 for b,p in zip(D['bones'],D['bh'])}; T_={b:p*100 for b,p in zip(D['bones'],D['bt'])}; w=sex=='CreatorFemale'; n=len(P)
    ix=lambda *a:W[:,[i for i,q in enumerate(g) if q.startswith(a)]].sum(1); d=np.zeros((n,3))
    for i,q in enumerate(g):
        s=q[-1]; v=np.array([0,0,-1.])
        if q.startswith(('upperarm','arm_soft')): v=unit(B['lowerarm_'+s]-B['upperarm_'+s])
        elif q.startswith('clavicle'): v=unit(B['lowerarm_'+s]-B['upperarm_'+s])*.6+np.array([0,.5,-.6])
        elif q.startswith('lowerarm'): v=unit(B['hand_'+s]-B['lowerarm_'+s])
        elif q.startswith('hand'): v=unit(B['middle_01_'+s]-B['hand_'+s])
        elif q[:-5] in FN: v=unit(B[q[:-5]+'_03_'+s]-B[q[:-5]+'_01_'+s])
        elif q.startswith(('foot','ball')): v=unit((B['ball_'+s]-B['foot_'+s])*[1,1,.5])
        elif q in('head','neck_01'): v=np.array([0,.9,-.45]) if q=='head' else np.array([0,.2,-1.])
        d+=W[:,i:i+1]*v
    V=G['V']; near=G['near']; hd=near*ss(-13,-9,V[:,2]); snout=np.array([0,G['ny']-1.5,G['nz']+.5]); dh=unit(G['Y']-snout)*[1,1.1,.9]+np.array([0,.4,0]); d=d*(1-hd[:,None])+unit(dh)*hd[:,None]; d=unit(d-(d*N).sum(1)[:,None]*N)
    x,y,z=P.T; ax=np.abs(x); ny,nz=N[:,1],N[:,2]; trunk=np.clip(ix('spine','pelvis','clav','breast','belly','butt'),0,1); nk=np.clip(ix('neck'),0,1)*(1-hd); arm=ix('upperarm','arm_soft'); fore=ix('lowerarm'); hand=ix('hand'); fing=ix(*FN); thigh=ix('thigh'); calf=ix('calf'); foot=ix('foot','ball'); arms=arm+fore+hand+fing
    back=ss(-.05,.55,ny); front=ss(.0,-.55,ny); pad=ss(-.1,-.6,nz)
    outer=np.where(arms>.5,ss(-.45,.35,nz+.55*ny),ss(-.45,.45,np.sign(x)*N[:,0]*.8+.35*ny-.25*front*(thigh>.3)))      # the weather side of a limb
    # joints: the skin folds there, small scales
    jn=np.zeros(n)
    for b,r in(('lowerarm',5.),('calf',7.),('hand',3.2),('foot',5.),('upperarm',6.),('thigh',8.)):
        for s in 'lr': jn=np.maximum(jn,np.exp(-((np.linalg.norm(P-B[b+'_'+s],axis=1)/r)**4)))
    jn*=(1-.65*outer)
    k=1. if w else 1.12; S=np.zeros(n); H=np.zeros(n); as_=np.ones(n)
    def put(m,size,high,asp=1.): 
        nonlocal S,H,as_
        S=S*(1-m)+size*m; H=H*(1-m)+high*m; as_=as_*(1-m)+asp*m
    S[:]=.55; H[:]=.045
    put(trunk,.42+.50*back,.035+.095*back); belly=trunk*front*ss(.5,.2,ix('breast')*1.0)*ss(9.5 if w else 11,6.5 if w else 8,ax)*(z<B['upperarm_l'][2]-2); put(belly,.60,.040,1.75); put(trunk*front*np.clip(ix('breast')*1.4,0,1),.34,.028)
    put(np.clip(arm,0,1),.36+.36*outer,.03+.06*outer); put(np.clip(fore,0,1),.34+.30*outer,.03+.055*outer); put(np.clip(thigh,0,1),.42+.40*outer,.03+.07*outer); put(np.clip(calf,0,1),.38+.36*outer,.03+.06*outer)
    put(np.clip(hand,0,1),.22+.20*outer,.02+.03*outer); put(np.clip(fing,0,1),.19+.13*outer,.018+.03*outer,1+.7*outer); put(np.clip(foot,0,1),.24+.20*ss(-.2,.5,nz),.02+.035*ss(-.2,.5,nz)); put(jn*.8,.26,.028)
    put(nk,.34+.36*back,.03+.075*back); put(nk*front,.27,.024)
    groin=np.exp(-((z-B['thigh_l'][2])/7.)**2)*ss(9,5,ax)*front; put(groin,.30,.022)
    # the head: plates on the snout and crown, beads on the cheeks and lids, a neat row along the lips
    v=G['Y']; er=G['er']; lo,up=G['seal']; dl=cKDTree(v[np.r_[lo,up]]).query(v)[0]; sn=ss(-1.,-3.5,v[:,1]); top=ss(.2,.75,nz); q=.23+.07*sn+.12*top*ss(-3,1,v[:,1])+.10*ss(5,10,v[:,1])*back; put(hd,q*k**.5,.026+.022*top+.03*ss(6,11,v[:,1])*back); put(hd*ss(-.3,-.8,nz),.27,.022)
    put(hd*ss(.75,.35,dl)*ss(3,1.5,v[:,1]),.27,.026,1.25); put(hd*ss(2.05,1.45,er),.13,.013); put(hd*ss(1.05,.95,er),.10,.006)
    lips=np.zeros(n)
    if G.get('human'):      # finer than on the big head: cheeks, brow and crown in even plates, small ones round nose, mouth and eyes, smooth lips
        q=.27+.05*ss(-1,4,v[:,2])+.10*ss(4.,9.,v[:,1])-.07*ss(3.2,1.2,np.linalg.norm(v-[0,G['ny'],G['nz']],axis=1))-.06*ss(2.2,1.0,dl); put(hd,q,.034); put(hd*ss(2.3,1.6,er),.15,.014); put(hd*ss(1.30,1.12,er),.10,.004); lips=hd*ss(.86,.50,dl+.10*np.abs(v[:,0]))*ss(2.6,2.2,ax)*ss(1.,0.,v[:,1]); put(lips,.115,.026)
    S=S*k*(.54+.10*hd); H=H*(.90+.50*hd); keel=back*trunk+.8*outer*np.clip(arm+fore+thigh+calf,0,1)+nk*back; keel=np.clip(keel,0,1)*(1-hd*.9)
    quiet=1-hd*(ss(.16,.04,dl) if G.get('human') else ss(.55,.12,dl)); H=H*quiet      # smooth lips: the skin sheet is drawn out thin there
    if SNAKE:      # even rows of long smooth scales, broad plates across the belly, joints finer; the head's are the python's own (sheet)
        S[:]=.55; H[:]=.05; as_[:]=.72; put(trunk,.56+.30*back,.050+.045*back,.72); put(np.clip(arm+thigh,0,1),.40+.22*outer,.040+.035*outer,.74); put(np.clip(fore+calf,0,1),.36+.20*outer,.036+.035*outer,.76)
        put(np.clip(hand+foot,0,1),.24+.14*ss(-.1,.5,nz),.024+.02*ss(-.1,.5,nz),.85); put(np.clip(fing,0,1),.20+.10*outer,.020+.02*outer,1.1); put(nk,.50+.14*back,.045+.03*back,.72); put(jn*.75,.28,.028,.85)
        sc_=np.clip(trunk*ss(.5,.2,ix('breast'))+nk,0,1)*front*ss(8. if w else 9.,5.5 if w else 6.5,ax); put(sc_,.80,.050,2.6); put(trunk*front*np.clip(ix('breast')*1.4,0,1),.36,.028,.8); put(groin,.32,.022,.8); side_=ss(.5,-1.5,v[:,1])*ss(.9,.3,nz); put(hd,.36+.16*back+.24*side_,.085+.02*back,.95); S*=k*.60; H*=1.05*quiet; keel=(.34+.26*back*np.clip(trunk+nk,0,1)+.12*outer*np.clip(arm+thigh,0,1))*(1-hd)
    # colour masks: R dark bars, each scale one colour or the other; G the second colour; B pale; A marks
    n1,n2,n3=noise(P,9,1),noise(P,4,2),noise(P,17,3); sidey=ss(.75,.2,np.abs(ny))
    bars=np.clip(ss(.10,.75,np.sin(z*2*np.pi/11.5+2.2*(n1-.5)*2+1.4*np.cos(x*.22))*.5+.5+(n2-.5)*.9),0,1)*back*trunk; saddle=np.exp(-(x/4.2)**2)*back*trunk*.55
    al=lambda a,b,s:(P-B[a+s])@unit(B[b+s]-B[a+s]); u=np.where(x>0,al('upperarm','hand','_l'),al('upperarm','hand','_r')); lz=np.where(arms>.5,u,z); ring=ss(.25,.8,np.sin(lz*2*np.pi/7.5+3*(n1-.5))*.5+.5+(n2-.5)*.7)*outer*np.clip(arm+fore+thigh+calf+hand*.6,0,1)
    n4=noise(P*[1,1,.45],1.9,6); front_=np.clip(nk+trunk*ss(B['neck_01'][2]-14,B['neck_01'][2],z),0,1)*front
    crown=hd*top*ss(.42,.62,n2+.25*(n1-.5)); R=np.clip(np.maximum.reduce([bars*.95,saddle,ring*.85,crown*.55,front_*ss(.60,.74,n4)*.5,nk*back*bars*0+nk*back*.35])+.10*(n2-.3)*back,0,1)
    wm=np.clip(ss(.45,.70,n3*.6+n2*.4)*.55+hd*.55+nk*.45*(1-.4*back)+trunk*sidey*.35,0,.95); under=np.clip(trunk*front*.95*ss(17,9.5,ax)+nk*front*ss(6.5,4.,ax)+hd*ss(-.1,-.7,nz)+arms*(1-outer)*.65+(thigh+calf)*(1-outer)*.55,0,1); palm=np.clip(hand+fing,0,1)*ss(.1,-.5,nz)+foot*ss(-.3,-.8,nz); pale=np.clip(under*(.80+.5*(n2-.5)-front_*(.18+.75*ss(.46,.66,n4))),0,1); pale=np.maximum(pale,.35*palm); wm=wm*(1-.75*pale)
    if SNAKE:      # ragged diamonds linked down the back, smaller blotches on the flanks and limbs, pale edges to them
        u=(z+3*(n1-.5))/12.5; dm=np.abs(u-np.floor(u)-.5)*2; dia=ss(.16,-.10,dm+.105*ax*(1+.5*(n2-.5))-.92+.35*(n2-.5)); u2=(lz+2*(n1-.5))/8.5; dm2=np.abs(u2-np.floor(u2)-.5)*2; small=ss(.15,-.12,dm2-.42+.9*(n2-.5))*outer
        rim=lambda q:np.exp(-((q-.35)/.22)**2)
        R=np.clip(np.maximum(dia*back*np.clip(trunk+nk,0,1),small*np.clip(arm+fore+thigh+calf+.4*trunk*sidey,0,1)*.85),0,1); wm=np.clip(np.maximum(wm*.45,rim(dia)*back*trunk*.9)+.25*hd*n2+.35*trunk*sidey*ss(.4,.7,n3),0,.95)
        pale=np.clip(np.maximum(under*(.86+.25*(n2-.5)),.35*palm),0,1); wm=wm*(1-.75*pale); h_=G['Y']; e_=G['E'](G['ec'][None])[0]; ha=np.abs(h_[:,0]); cy=np.clip(h_[:,1]-e_[1],-3,14); spear=np.exp(-(ha/(.55+.42*np.clip(cy+2.5,0,9)))**4)*ss(-2.2,.5,cy)*ss(e_[2]-1.,e_[2]+1.2,h_[:,2]); edge=np.exp(-((ha/(.55+.42*np.clip(cy+2.5,0,9))-1.18)/.20)**2)*ss(-2.,1.,cy)*ss(e_[2]-1.,e_[2]+1.2,h_[:,2])
        cq=G['corner']; f_=(h_[:,1]-e_[1])/(cq[1]+2.5-e_[1]); zl=e_[2]+(cq[2]+.9-e_[2])*np.clip(f_,-.6,1.5); st=np.exp(-((h_[:,2]-zl)/(.42+.50*np.clip(f_,0,1.3)))**4)*(ha>1.2)*ss(-.55,-.2,f_)*ss(1.7,1.2,f_); stl=np.exp(-((h_[:,2]-zl-1.05-.5*np.clip(f_,0,1.3))/.35)**2)*(ha>1.2)*ss(.0,.3,f_)*ss(1.7,1.2,f_)
        R=np.maximum(R,G['near']*np.maximum(spear*(.75+.5*(n2-.5)),st*(.95+.3*(n2-.5)))); wm=np.maximum(wm,G['near']*np.maximum(edge,stl)*.85*(1-R)); pale=pale*(1-.85*G['near']*np.maximum(st,.6*spear))
    r=v; stripe=hd*np.exp(-((r[:,2]-(-.2+.02*r[:,1]))/.62)**2)*ss(.8,2.,r[:,1])*ss(10.5,8.,r[:,1])*(er>1.0); lipbar=hd*ss(1.5,.5,dl)*ss(.35,.65,np.sin(r[:,1]*2*np.pi/1.55)*.5+.5)*.55*ss(3.5,2.,r[:,1])*(np.abs(r[:,0])>.9); eyer=hd*ss(1.40,1.12,er)*.8
    if SNAKE: stripe,lipbar,eyer=stripe*0,lipbar*0,eyer*.45      # its band runs through the eye (above), its lips are plain, and no painted lids
    mark=np.clip(np.maximum.reduce([stripe,lipbar,eyer]),0,1)
    if G.get('human'): mark=np.clip(hd*ss(1.42,1.2,er)*.75,0,1); R=R*(1-hd*.6); pale=np.maximum(pale*(1-hd*.5),.45*hd*ss(2.6,.8,dl)); wm=wm*(1-.4*hd)
    vis=G['vis']; inn=(vis<.10)&(np.abs(V[:,0])<4.)&(V[:,2]<-4.4)&near; dark=inn*1.; lid=near*ss(.86,.74,er*(1. if G.get('human') else 1.06/G['S']['eye']))*(np.abs(V[:,2])<2.6); bare=np.maximum.reduce([dark,lid,lips*.52])
    return dict(S=S,H=H,asp=as_,keel=keel,d=d,masks=np.c_[R*(1-pale*.75),wm,pale,mark],bare=bare,shade=np.clip((1-dark)*(1-lid)+.16*lid,0,1),head=hd*quiet,nk=nk*ss(-1.,.3,front+.6*(1-back)),jn=jn*(1-.6*outer)*(1-hd),lz=lz,er=np.where(near,er,9.))
# ---- the scales themselves: seeds spread over the skin by size, pushed apart, then every texel told which one it is on
@numba.njit(parallel=True,fastmath=True,cache=True)
def _own(Q,NQ,C,d,s,N,la,lc,sz,J,lap):
    """for each point the scale it is on: index; its place on it (-1..1 along, across); how far in from the edge (0..1); the shadow of the
    one over it. Side by side where lap is low (each point to its nearest), else like roof tiles: the uppermost that reaches here."""
    n,k=J.shape; I=np.empty(n,np.int32); O=np.empty((n,4),np.float32)
    for i in numba.prange(n):
        q0=q1=1e9; b0=-1; top=-1e9; bt=-1; at=ct=rt=0.; a0=c0=0.; sh=0.
        for m in range(k):
            j=J[i,m]; e0=Q[i,0]-C[j,0]; e1=Q[i,1]-C[j,1]; e2=Q[i,2]-C[j,2]
            if NQ[i,0]*N[j,0]+NQ[i,1]*N[j,1]+NQ[i,2]*N[j,2]<-.1: continue
            a=(e0*d[j,0]+e1*d[j,1]+e2*d[j,2])/la[j]; c=(e0*s[j,0]+e1*s[j,1]+e2*s[j,2])/lc[j]; h=(e0*N[j,0]+e1*N[j,1]+e2*N[j,2])/sz[j]; q=np.sqrt(a*a+c*c+.5*h*h)
            if q<q0: q1=q0; q0=q; b0=j; a0=a; c0=c
            elif q<q1: q1=q
            r=np.sqrt(a*a+c*c*(1+.35*max(a,0.)))/1.42
            if r<1 and a>top: top=a; bt=j; at=a; ct=c; rt=r
        if lap[i]>.5 and bt>=0:
            for m in range(k):      # the edges of those above, near by
                j=J[i,m]
                if j==bt: continue
                e0=Q[i,0]-C[j,0]; e1=Q[i,1]-C[j,1]; e2=Q[i,2]-C[j,2]; a=(e0*d[j,0]+e1*d[j,1]+e2*d[j,2])/la[j]; c=(e0*s[j,0]+e1*s[j,1]+e2*s[j,2])/lc[j]
                if a>at: r=np.sqrt(a*a+c*c*(1+.35*max(a,0.)))/1.42; sh=max(sh,np.exp(-max(r-1,0.)/.13))
            I[i]=bt; O[i,0]=at; O[i,1]=ct; O[i,2]=1-rt; O[i,3]=sh
        else: I[i]=max(b0,0); O[i,0]=a0; O[i,1]=c0; O[i,2]=min(q1-q0,2.); O[i,3]=0
    return I,O
class Laid:
    "scales as laid: middles, ways, sizes"
    def __init__(s,P,T,Z,k,b,fac=1.):
        f=lambda q:(q[T[k]]*(b[...,None] if q.ndim>1 else b)).sum(1); s.C=f(P); s.N=unit(f(Z['N'])); d=f(Z['d']); s.d=unit(d-(d*s.N).sum(1)[:,None]*s.N); s.s=np.cross(s.N,s.d); s.sz=f(Z['S'])*fac; a=np.sqrt(f(Z['asp'])); s.la,s.lc=s.sz/a,s.sz*a; s.tree=cKDTree(s.C)
    def at(s,Q,NQ,lap,wide=10):
        j=s.tree.query(Q,k=wide,workers=-1)[1]; F=lambda q:np.ascontiguousarray(q,'f4'); return _own(F(Q),F(NQ),F(s.C),F(s.d),F(s.s),F(s.N),F(s.la),F(s.lc),F(s.sz),j.astype('i4'),F(lap))
def mixed(r,keel):
    if SNAKE: return .94+.12*r
    "no two neighbours alike: many small scales, one in nine a big boss, and where they overlap a milder mix"
    return np.where(keel>.30,np.where(r<.14,1.30,.90+.12*r),np.where(r<.105,1.80,np.where(r<.30,1.12,.84)))
def crease(v,p,w=.075):
    "folds p apart: how deep in one (1 in its middle), and the swell of the skin between two"
    f=(v/p-np.floor(v/p)-.5)*p; return np.exp(-(f/w)**2),np.cos(np.clip(f/p,-.5,.5)*2*np.pi)*-.5+.5
def folds(Q,nk,jn,lz,er,hd):
    "the loose skin's folds: rings round the throat, the insides of the joints, round the eyes. cm of height, and how dark"
    a,pa=crease(Q[:,2]+.9*(noise(Q,3.1,31)-.5)*2+.16*np.abs(Q[:,0]),2.1,.085); b,pb=crease(lz+.35*(noise(Q,1.6,32)-.5)*2,.85,.06); c,pc=crease(er+.10*(noise(Q,.9,33)-.5)*2,.30,.032)
    we=hd*ss(.98,1.10,er)*ss(2.0,1.45,er); br=ss(.30,.55,noise(Q,2.3,34)); nk=nk*(.45+.55*br); jn=jn*ss(.35,.75,jn)
    return .075*nk*(pa-.5-1.1*a)+.030*jn*(pb-.5-1.1*b)+.022*we*(pc-.5-1.1*c),1-np.clip(.55*nk*a+.45*jn*b+.40*we*c,0,.7)
def seeds(P,T,Z,rng,rounds=12):
    "spread by size, then pushed apart until they lie evenly"
    A=np.linalg.norm(np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]]),axis=1)/2; dens=(1/(np.pi*.96*Z['S']**2))[T].mean(1)*A; n=int(dens.sum()); cum=np.cumsum(dens); m=n*12
    k=np.minimum(np.searchsorted(cum,(np.arange(m)+rng.random(m))/m*cum[-1]),len(T)-1); u=rng.random((m,2)); f=u.sum(1)>1; u[f]=1-u[f]; b=np.c_[1-u.sum(1),u]; g=lambda q:(q[T[k]]*b[...,None]).sum(1); X=g(P); NX=g(Z['N']); tx=cKDTree(X); at=rng.permutation(m)[:n]; no=np.zeros(m); big=rng.random(n); fac=mixed(big,(Z['keel'][T[k[at]]]*b[at]).sum(1))
    for r in range(rounds):
        i=Laid(P,T,Z,k[at],b[at],fac).at(X,NX,no,12)[0]; w=np.maximum(np.bincount(i,minlength=n),1); c=np.stack([np.bincount(i,X[:,a],n)/w for a in range(3)],1); c=np.where(w[:,None]>1,X[at]+1.25*(c-X[at]) if r<rounds-3 else c,X[at]); at=tx.query(c,workers=-1)[1]
    fac=mixed(big,(Z['keel'][T[k[at]]]*b[at]).sum(1)); L=Laid(P,T,Z,k[at],b[at],fac); d,j=L.tree.query(L.C,k=8,workers=-1); keep=~((d<.62*L.sz[j])&(j!=np.arange(n)[:,None])&(fac[j]>fac[:,None])).any(1)      # none inside a bigger one
    return k[at][keep],b[at][keep],fac[keep]
def sheet(sex,G,P,T,Z,size,relief,part=1500000):
    D=G['D']; uv=D['body_uv'].astype(float); tr,own,B=raster(uv,D['body_ls'],size); on=np.flatnonzero(own.ravel()>=0); tv=D['body_lv'][tr]; rng=np.random.default_rng(21); f=lambda q,k,b:(q[T[k]]*(b[...,None] if q.ndim>1 else b)).sum(1); *kb,fac=seeds(P,T,Z,rng); L=Laid(P,T,Z,*kb,fac); C=L.C; print(sex,len(C),'scales on',len(on),'texels',flush=True)
    num=rng.random(len(C)).astype('f4'); tilt=rng.normal(0,1,(len(C),2)).astype('f4'); out=np.zeros((size*size,3),'u1'); pack=lambda v:(v*255+.5).astype('u1'); H=Z['H']; K=Z['keel']; S=Z['S']; hd=Z['head']
    def look(o,ow,bw):
        t=tv[ow[o]]; w=bw[o].astype(float); g=lambda q:(q[t]*(w[...,None] if q.ndim>1 else w)).sum(1); Q=g(P); NQ=unit(g(Z['N'])); kl=g(K); tiled=(kl>.30).astype('f4'); j,O=L.at(Q,NQ,tiled,16); big=fac[j]; fh,fl=folds(Q,g(Z['nk']),g(Z['jn']),g(Z['lz']),g(Z['er']),g(hd)); a,c,e,sh=O.T; h=g(H)*np.clip(big,.8,1.7)**.8; sz=g(S)
        ridge=(kl if not SNAKE else np.maximum(kl-.40,0)*1.6)*np.exp(-(c/.16)**2)*ss(-.9,.5,a); fine=noise(Q,.06,5)-.5; grow=np.sin((np.hypot(a,c)*2.6+noise(Q,.4,8)*.6)*2*np.pi)
        flat=ss(.0,.45,e)*(.62+.38*np.sqrt(np.clip(1-.8*(a*a+c*c),.05,1))+.10*(tilt[j,0]*a+tilt[j,1]*c)); tile=(.45+.42*np.clip(a,-1,1.3)+.42*ridge)*(.72+.28*ss(0,.16,e))+.06*(tilt[j,0]*c); high=h*(np.where(tiled>0,tile,flat)+fine*.10+grow*.025)+(tiled<1)*(big>1.5)*h*.35*np.clip(1-a*a-c*c,0,1)+(0 if SNAKE else on_head(relief,Q,NQ,g(hd)))+fh
        light=np.where(tiled>0,(1-.68*sh)*(.80+.16*np.clip(a,-1,1.3))*(1+.22*ridge)*(.86+.14*ss(0,.10,e)),.50+.14*(1-g(hd))+(.50-.14*(1-g(hd)))*ss(.0,.30,e))*(.45+.55*ss(.0,.14,e))*(.84+.32*noise(Q,1.7,9))*(.90+.20*noise(Q,.12,10))*fl*(1+.10*(big>1.5))
        no_=num[j]
        if SNAKE:      # the head: the python's own scales, as the CT picture has them
            wh=ss(.15,.7,g(hd)); e_,n_,lw_=np.zeros((3,len(Q))); k_=wh>0
            if k_.any(): e_[k_],n_[k_],cv_,lw_[k_]=relief(Q[k_],NQ[k_]); wh[k_]*=cv_
            gr_=(noise(Q,.045,11)-.5)*.030+(noise(Q,.11,12)-.5)*.022; own_=(1-lw_)*(high-h*.6)*.30; high=high*(1-wh)+(.075+np.where(e_>0,.05*np.tanh(e_*1.7/.05),e_*1.7)+gr_+own_)*wh;      # small scales of its own on the scan's plates too, and no plate cut off flat
            light=light*(1-wh)+wh*(.64+3.2*np.clip(e_,-.07,.03))*(1-(1-lw_)*(1-np.clip(light/.9,.45,1.05))*.7)*(.88+.24*noise(Q,1.7,9))*(.92+.16*noise(Q,.12,10))*(.93+.14*n_); no_=np.where(wh>.5,n_,no_)
        return np.clip(np.c_[no_,(high+.05)/.2,light*.62],0,1)
    for i in range(0,len(on),part): o=on[i:i+part]; out[o]=pack(look(o,own.ravel(),B.reshape(-1,3)))
    # Where one texel covers much skin (the human mouth drawn out into a snout) it is the mean of what lies in it, or every slanting edge is a saw.
    q=uv[tr]*size; X_=P[tv]; e1,e2,E1,E2=q[:,1]-q[:,0],q[:,2]-q[:,0],X_[:,1]-X_[:,0],X_[:,2]-X_[:,0]; dt=e1[:,0]*e2[:,1]-e1[:,1]*e2[:,0]; dt=np.where(np.abs(dt)<1e-9,1e-9,dt)[:,None]; wide=np.maximum(np.linalg.norm((E1*e2[:,1:]-E2*e1[:,1:])/dt,axis=1),np.linalg.norm((E2*e1[:,:1]-E1*e2[:,:1])/dt,axis=1))
    co=on[(wide[own.ravel()[on]]>.022)&(hd[tv[own.ravel()[on]]].mean(1)>.05)&SNAKE]; su=np.zeros((len(co),3)); n_=np.zeros(len(co)); print(len(co),'coarse texels')
    for a in range(9):
        _,ow,bw=raster(uv+(np.array([a%3-1,a//3-1])/3)/size,D['body_ls'],size); ow=ow.ravel(); k=ow[co]>=0
        for i in range(0,len(co),part): c=slice(i,i+part); h=np.flatnonzero(k[c])+i; su[h]+=look(co[h],ow,bw.reshape(-1,3)); n_[h]+=1
    h=n_>0; out[co[h]]=pack(su[h]/n_[h,None])
    out[co]=pack(evened(out[co]/255.,(P[tv[own.ravel()[co]]]*B.reshape(-1,3)[co][...,None]).sum(1),wide[own.ravel()[co]]))
    m=np.zeros(size*size,bool); m[on]=True; im=out.reshape(size,size,3); m=m.reshape(size,size); im[~m]=(128,60,130); return spread(im,m,8)
def evened(c,X,wide,k=28):
    "texels that are long one way and short the other: no finer the short way than they can be the long way, or slanting edges come out as teeth"
    from scipy.spatial import cKDTree as KD
    o=c.copy(); go=np.flatnonzero(wide>.03); t=KD(X)
    for i in range(0,len(go),200000): g=go[i:i+200000]; d,j=t.query(X[g],k=k,workers=-1); w=np.exp(-(d/(.55*np.minimum(wide[g],.14)[:,None]))**2); o[g]=(c[j]*w[...,None]).sum(1)/w.sum(1,keepdims=True)
    return o
def on_head(f,Q,NQ,w):
    o=np.zeros(len(Q)); k=w>.01
    if f and k.any(): o[k]=f(Q[k],NQ[k])*w[k]
    return o
def raised(f,L,G,k=1.):
    "the scan's relief and the lines over the forehead"
    t=cKDTree(np.vstack(L)+G['c']*100)
    def r(Q,NQ): d=t.query(Q,workers=-1)[0]; return f(Q,NQ)+.105*k*np.exp(-(d/.21)**2)+.04*k*np.exp(-(d/.45)**2)
    return r
def scan_relief(G,sex):
    "what the scan has that the pawn's coarser head can't: its own bumps and folds, cm over its smoothed self"
    import lizd; S=G['S']; p,t=lizd.scan(S); p=lizd.even(p,t) if 0 else p; p=lizd.worn(p,S); _,A=lap(len(p),t); M=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A; q=p.copy()
    for _ in range(45): q=q+.6*(M@q-q)
    n=vnorm(q,t); e=((p-q)*n).sum(1); e-=np.median(e); tr=cKDTree(p+G['c']*100); no=n
    def f(Q,NQ):
        d,j=tr.query(Q,k=4,workers=-1); w=1/np.maximum(d,.02)**2*((no[j]*NQ[:,None]).sum(2)>.2); s=w.sum(1); v=(e[j]*w).sum(1)/np.maximum(s,1e-6); return np.clip(v,-.05,.07)*(s>0)*ss(1.2,.5,d[:,0])*.8
    return f
def scan_scales(G,sex):
    "the python's own scales: how high each point of its head lies over its smooth shape (cm), and a number for each scale. cached"
    import lizd; S=G['S']; Z=np.load('snkfine.npz'); p=lizd.worn(Z['p']*100.,S); t=Z['t']; n=vnorm(p,t); sub=np.random.default_rng(1).permutation(len(p))[:14000]; T1=cKDTree(p[sub]); d,j=T1.query(p,k=64,workers=-1); w=np.exp(-(d/.75)**2)*((n[sub][j]*n[:,None]).sum(2)>.3); e=-(((p[sub][j]-p[:,None])*n[:,None]).sum(2)*w).sum(1)/np.maximum(w.sum(1),1e-6)
    d,j=T1.query(p,k=64,workers=-1); w=np.exp(-(d/1.1)**2); e-=(np.clip(e[sub][j],-.05,.05)*w).sum(1)/w.sum(1); _,A=lap(len(p),t); core=e>.004; B=A[core][:,core]; nc,l=sp.csgraph.connected_components(B,False); lab=-np.ones(len(p),int); ci=np.where(core)[0]; lab[ci]=l; big=np.bincount(l)>12; ok=ci[big[l]]; q=cKDTree(p[ok]).query(p)[1]; lab=lab[ok][q]; num=np.random.default_rng(5).random(nc)[lab]; e=np.clip(e,-.062,.05); T2=cKDTree(p+G['c']*100); w=np.exp(-(d/.9)**2); rich=(np.abs(e[sub][j])*w).sum(1)/w.sum(1)
    q=G['Y'][G['seal'][1]]; mid_=np.abs(q[:,1]).max()*0+q[:,1].max(); o=np.argsort(np.arctan2(np.abs(q[:,0]),mid_-q[:,1])); q=np.abs(q[o])*[1,0,0]+q[o]*[0,1,1]; la=np.arctan2(q[:,0],mid_-q[:,1]); la,u=np.unique(la.round(3),return_index=True); q=q[u]; q=np.array([q[np.abs(la-a)<.05].mean(0) for a in la]); lzs=q[:,2]; lss=np.r_[0,np.cumsum(np.linalg.norm(np.diff(q,axis=0),axis=1))]; m_=1. if sex=='CreatorFemale' else 1.18; corner_=G['corner']; eye_=G['E'](G['ec'][None])[0]; print('scales on the head',len(np.unique(lab)))
    def f(Q,NQ):
        d,j=T2.query(Q,k=5,workers=-1); w=1/np.maximum(d,.012)**2; s=w.sum(1); far=ss(1.0,.45,d[:,0]); e_=(e[j]*w).sum(1)/s; no=num[j[:,0]].copy()
        cover=far*ss(.023,.034,(rich[j]*w).sum(1)/s)
        # both lips: one row of tall plates, with the python's heat pits in the front of the upper row and the back of the lower
        q=Q-G['c']*100; a_=np.arctan2(np.abs(q[:,0]),mid_-q[:,1]); k=np.interp(a_,la,np.arange(len(la))); lz,ls=np.interp(k,np.arange(len(la)),lzs),np.interp(k,np.arange(len(la)),lss); h=q[:,2]-lz; up_=h>0; H_=np.where(up_,1.02,.86)*m_; u=ls/(.98*m_)+np.where(up_,0,.5); i_=np.floor(u); fx=np.abs(u-i_-.5)*2; hh=np.abs(h)/H_; no2=np.mod(np.sin(i_*12.9898+up_*78.2)*43758.5453,1)
        ed=np.maximum(fx**6,np.abs(2*hh-1)**7); pl=.045*(1-np.clip(ed,0,1))-.075*ss(.80,1.,np.maximum(fx,np.abs(2*hh-1)*(hh>.5))); isp=np.where(up_,(i_>=1)&(i_<=4),(i_>=7)&(i_<=11)); pl-=isp*.10*np.exp(-((u-i_-.5+.18*(hh-.56))/.17)**2-((hh-.56)/.20)**2)
        lw=ss(1.10,1.0,hh)*(ls<lss[-1]*1.02)*(q[:,1]<corner_[1]+.6)*(d[:,0]<1.6)
        torn=ss(.95,1.10,h/m_)*ss(3.3,2.7,h/m_)*ss(eye_[1]+.7,eye_[1]-.1,q[:,1])*ss(.55,.9,np.abs(q[:,0])); return e_*(1-lw)+pl*lw,np.where(lw>.5,no2,no),np.maximum(cover*(1-torn),lw),lw      # torn: where the picture has a rip
    return f
# ---- horn: the crest down the nape and tail, spikes behind the jaw, small ones over the eye
def horn(base,out,lean,L,r,flat,side,rows=6,k=8):
    "one spine: a flattened cone that leans back. points, faces, how far along"
    out,lean=unit(out),unit(lean); P=[]; s=np.linspace(0,1,rows)
    for t in s:
        c=base+out*L*(t*.95-.18*(1-t)**3)+lean*L*.55*t*t; q=r*(1-t)**.75+.012; f=unit(lean-(lean@out)*out); P+=[c+f*np.cos(a)*q+side*np.sin(a)*q*flat for a in np.linspace(0,2*np.pi,k,endpoint=False)]
    return np.array(P),[(i*k+j,i*k+(j+1)%k,(i+1)*k+(j+1)%k,(i+1)*k+j) for i in range(rows-1) for j in range(k)],np.repeat(s,k)
def spikes(G,sex,P,N,T,masks,lines,fan=None):
    w=sex=='CreatorFemale'; c=G['c']*100; Y=G['Y']; near=G['near']; rng=np.random.default_rng(8); out=[]
    from scipy.spatial import cKDTree as K
    idx=np.where(near&~G['ins'])[0]; t=K(Y[idx]); size=.92 if w else 1.25
    def add(at,L,r,flat,lean,up=None,back=True):
        i=idx[t.query(at)[1]]; b=P[i]; n=N[i]; n=n if up is None else unit(n+np.array(up)); ln=np.array(lean,float); sd=unit(np.cross(n,ln)); q,f,s=horn(b,n,ln,L,r,flat,sd); m=masks[i].copy(); out.append((q,f,s,i,m))
    if SNAKE:      # no crest, no frill, no horn on brow or jaw (sneed: never to be taken for a lizard-kin): only the nape's last scales lift a little
        for k in range(8):
            y=rng.uniform(7.5,13.5); x=rng.normal(0,3.0); cand=idx[(np.abs(Y[idx,0]-x)<.6)&(Y[idx,1]>5.5)&(Y[idx,2]<-4.5)&(N[idx,1]>.35)]
            if len(cand): b=cand[np.argmin(np.abs(Y[cand,1]-y)+.25*np.abs(Y[cand,2]-rng.uniform(-13,-5)))]; add(Y[b],size*rng.uniform(.30,.45),.34,.60,[0,.95,-1.3])
        return out
    # crest: from the crown down the middle of the nape
    mid=np.where(near&~G['ins']&(np.abs(Y[:,0])<.7)&(Y[:,1]>5)&(N[:,1]>-.2)&(P[:,2]>c[2]-(17 if w else 20)))[0]; path=Y[mid]; o=np.argsort(np.arctan2(path[:,2]+4,path[:,1]-3)*-1); path=path[o]*[0,1,1]; ln=np.r_[0,np.cumsum(np.linalg.norm(np.diff(path,axis=0),axis=1))]; from scipy.ndimage import gaussian_filter1d as gf; path=gf(path,3,axis=0,mode='nearest'); ln=np.r_[0,np.cumsum(np.linalg.norm(np.diff(path,axis=0),axis=1))]; x=.5
    while x<ln[-1]-.3:
        f=x/ln[-1]; L=size*(.75+1.35*np.sin(np.pi*min(1,f*1.05+.02))**.8)*rng.uniform(.88,1.10); add([0,np.interp(x,ln,path[:,1]),np.interp(x,ln,path[:,2])],L,.46*L**.6,.30,[0,.95,-.85]); x+=.42*L**.55+.16
    # tufts of spikes behind the jaw and beside the eardrum, as on the scan
    for sg in(1,-1):
        for y,z,m,L0 in((6.6,-4.3,7,1.0),(9.0,-2.6,7,1.1),(10.2,.8,6,.95)):
            for j in range(m):
                r_=.95*np.sqrt(j/m); a=j*2.4; L=size*L0*(1.05-.60*r_)*rng.uniform(.8,1.12); q=np.array([sg*8.,y+r_*np.cos(a)*1.25,z+r_*np.sin(a)*1.0]); cand=idx[(Y[idx,0]*sg>2.5)]; k=cand[np.argmin(((Y[cand,1:]-q[1:])**2).sum(1)-.02*np.abs(Y[cand,0]))]; add(Y[k],L,.36*L**.7,.8,[sg*.25,1.1,-.12])
    # small ones along the lines over the forehead, growing towards the crown
    rng=np.random.default_rng(12); lashes=[]
    for q in lines:
        x=.25
        while x<len(q)*.05-.2:
            f=x/(len(q)*.05)
            if G.get('human'):      # a keel: broad thin plates that stand into each other, rising to spines at the crown
                L_=(.30+(.75 if w else .85)*f**1.6)*rng.uniform(.88,1.12); add(q[int(x/.05)],L_,.25+.09*f,.36,[0,1.,.15]); x+=.27+.10*f; continue
            L_=(.30+(.58 if w else .62)*f**1.3)*rng.uniform(.85,1.15); add(q[int(x/.05)],L_,.17+.12*f,.45,[0,1.,.15]); x+=.27+.30*f
    if G.get('human') and w:      # dark spines along the upper lids, where a person has lashes
        D=G['D']; K_=list(D['body_keys']); V=G['V']
        for sg,k_ in((1,'Left'),(-1,'Right')):
            dz=-D['body_d'][K_.index('Face_AK_eyeBlink'+k_)][:,2]*100; own=np.where(near&(G['vis']>.05)&(dz>.35*dz.max()))[0]; sx=V[own,0]*sg; lo,hi=sx.min(),sx.max()
            for f in np.linspace(.22,.97,17):      # the upper lid's edge is what comes down furthest in a blink
                at=lo+(hi-lo)*f; q=own[np.abs(sx-at)<.10]
                if not len(q): continue
                i=q[np.argmax(dz[q]-.25*np.abs(V[q,0]*sg-at))]; wy=unit(np.array([sg*(.10+.75*f*f),-1.0,.12])); q_,f_,s_=horn(P[i]-wy*.02,wy,np.array([sg*f*.4,-.1,1.3]),.34+.34*f,.036,.8,unit(np.cross(wy,[0,0,1.])),5,5); lashes.append((q_,f_,s_,i,np.array([1.,0,0,1.])))
    if fan is not None:      # what the folded frill lies on is bare; a row of small spines stands before its root
        t2=K(np.vstack([fan['web_flat'],fan['rib_flat']])); out=[o for o in out if t2.query(o[0].mean(0)-c)[0]>.75]
        r_=fan['rib_root']; s_=np.linspace(0,len(r_)-1,(len(r_)-1)*3+1); q=np.stack([np.interp(s_,np.arange(len(r_)),r_[:,a]) for a in range(3)],1)
        for i,p_ in enumerate(q):
            add(p_+[0,-.75-.25*(i%2),0],rng.uniform(.45,.75)*(1.25 if i%3==0 else .8),.17,.7,[0,.8,0])
    return out+lashes
# ---- the tail: as thick as the hips can carry, higher than wide, ringed, a keel that turns into the crest
def tail_of(D,sex):
    w=sex=='CreatorFemale'; bh={b:p*100 for b,p in zip(D['bones'],D['bh'])}; end=D['bt'][list(D['bones']).index('tail_07')]*100; J=np.vstack([bh['tail_0%d'%i] for i in range(1,8)]+[end]); J[:,0]=0; J2=J.copy(); J2[0]=J[0]+[0,-4.5,1.2]; cu=np.r_[0,np.cumsum(np.linalg.norm(np.diff(J,axis=0),axis=1))]; ln=(122 if w else 130) if SNAKE else 101 if w else 108; n=110
    x=np.linspace(0,1,n); at=x*ln; pc=np.stack([np.interp(np.minimum(at,cu[-1]),cu,J2[:,a]) for a in range(3)],1); pc+=np.maximum(at-cu[-1],0)[:,None]*unit(J[-1]-J[-2])
    for _ in range(60): pc[1:-1]=.5*pc[1:-1]+.25*(pc[2:]+pc[:-2])
    d=unit(np.gradient(pc,axis=0)); r=np.interp(x,[0,.05,.12,.25,.45,.7,.9,1],[8.2,7.8,7.1,6.0,4.6,2.8,1.35,.40] if SNAKE else [8.2,7.7,6.8,5.3,3.5,1.95,.95,.45])*(1 if w else 1.17)*np.sqrt(np.clip(1-np.clip((x-.975)/.026,0,1)**2,0,1))
    whorl=1+(0 if SNAKE else .028)*ss(.12,.3,x)*np.maximum(0,np.sin(x*2*np.pi*34))**2; r=r*whorl; P=[];F=[];tt=[];uv=[];u0=0; sd=unit(np.cross(d,[0,0,1.])); up=np.cross(sd,d); cuts=[0,44,74,n-1]; reps=[3,2,1]; vv=np.r_[0,np.cumsum(np.diff(at)/(2*np.pi*(r[1:]+r[:-1])/2))]
    for a,b,rp in zip(cuts[:-1],cuts[1:],reps):
        m=36 if rp==3 else 28 if rp==2 else 20; o=len(P)
        for i in range(a,b+1):
            for j in range(m+1):
                th=2*np.pi*j/m; cx,sx=np.cos(th),np.sin(th); hi=1+(0 if SNAKE else .10)*max(sx,0)**6+.03*sx; P.append(pc[i]+(sd[i]*cx*.90*(1-.10*abs(sx))+up[i]*sx*1.06*hi)*max(r[i],.02)); tt.append(x[i]); uv.append((j/m*rp,vv[i]*rp*1.17))
        F+=[(o+(i-a)*(m+1)+j,o+(i-a)*(m+1)+j+1,o+(i-a+1)*(m+1)+j+1,o+(i-a+1)*(m+1)+j) for i in range(a,b) for j in range(m)]
    return np.array(P),F,np.array(tt),np.array(uv),pc,d,up,sd,r,x,ln,J
def tail_masks(P,x,up,pc,N):
    n1=noise(P,5,1); n2=noise(P,2.2,2); th=(N*np.repeat([[0,0,1.]],len(P),0)).sum(1); top=ss(-.35,.35,th); band=ss(.15,-.12,np.abs(np.mod(x*9+.5*(n1-.5),1)-.5)*2-.45+.35*(1-top)+.6*(n2-.5)) if SNAKE else ss(.35,.72,np.sin(x*2*np.pi*11+1.6*(n1-.5))*.5+.5+(n2-.5)*.4); R=np.clip(band*(.35+.65*top)+.25*ss(.85,1,x),0,1); pale=ss(.1,-.6,th)*ss(.75,.2,x)*.85; return np.c_[R*(1-.7*pale),np.clip(.30+.5*(n1-.4),0,1)*(1-pale),pale,np.zeros(len(P))]
def write(sex,folder,size=4096):
    w=sex=='CreatorFemale'; G=design(sex); D=G['D']; V,Y,near,c=G['V'],G['Y'],G['near'],G['c']; J=carry(G); g=list(D['body_g']); W=D['body_w']; V0=D['body_co'].astype(float)*100; B={b:p*100 for b,p in zip(D['bones'],D['bh'])}; T=G['T']
    def sparse(o,name,d,least=2e-5): i=np.where(np.abs(d).max(1)>least)[0]; o[name+'_i']=i.astype('i4'); o[name+'_d']=d[i].astype('f4')
    Y=over_eye(G,Y); G['Y']=Y; out=dict(body=D['body_co'],c=c); sparse(out,'KinHead',(Y-V)/100*head_only.held(D['body_co'],c)[:,None]); hy,t1=fingers(V0,W,g,B); fy,t2=toes(V0,G['A'],B,W,g); sparse(out,'KinBody',np.zeros_like(V0)); sparse(out,'KinHands',(hy-V0)/100); sparse(out,'KinFeet',(fy-V0)/100)
    done=[]; K=list(D['body_keys'])
    for k in K:
        if not k.startswith('Face_AK_'): continue
        d=D['body_d'][K.index(k)]*100.; Z=over_eye(G,Y+moved(G,J,{k[8:]:SHARE.get(k[8:],1.)}))-Y; diff=(Z-d)*near[:,None]
        if np.abs(diff).max()>.02: sparse(out,'Face_'+k[8:],diff/100,1e-4); done.append(k[8:])
    e=D['eyes_co']; out.update(faces=np.array(done),eyes=e,eyes_d=(G['ye']/100+c-e).astype('f4'),corner=G['corner'],nz=G['nz'],ny=G['ny'],hole=np.zeros(0,'i4'))
    te=teeth_of(G); P_=[];T_=[];low=[];n=0
    for q in te: P_.append(q['p']); T_.append(q['f']+n); low.append(np.full(len(q['p']),q['low'])); n+=len(q['p'])
    q=np.vstack(P_); low=np.concatenate(low); h=hinge(G,1.); hq=np.where(low[:,None],h(q),q); G2={**G,'Y':over_eye(G,Y+moved(G,J,{'jawOpen':1.}))}; i=0      # nor through the jaw when it hangs open
    for t_ in te:
        n_=len(t_['p']); hq[i:i+n_]=within(G2,hq[i:i+n_],t_['groups']) if t_['low'] else hq[i:i+n_]+t_.get('open',0); i+=n_
    out.update(teeth=(q/100+c).astype('f4'),teeth_t=np.vstack(T_).astype('i4'),teeth_low=low,teeth_c=np.vstack([q_['c'] for q_ in te]).astype('f4'),teeth_open=((hq-q)/100).astype('f4'))
    from tongue import tongue,JAW
    to=tongue(G,te,sex); out.update(tongue=(to['p']/100+c).astype('f4'),tongue_f=np.array([f for f in to['f'] if len(f)==4]),tongue_ends=np.array([f for f in to['f'] if len(f)>4]),tongue_c=to['c'].astype('f4'),tongue_t=to['t'].astype('f4'),tongue_x=to['x'].astype('f4'),tongue_open=(to['open']/100).astype('f4'),tongue_Side=(to['side']/100).astype('f4'))
    for k,jaw in JAW.items(): out['tongue_'+k]=((to['poses'][k]-to['p']-jaw*to['open'])/100).astype('f4')
    cp,cf=claws(t1+t2,((1.25,.70) if w else (1.45,.85)) if SNAKE else (1.85,1.75) if w else (2.15,2.0)); out.update(claw=(cp/100).astype('f4'),claw_f=np.array(cf),claw_bone=np.array([('ball_' if x[3].startswith('toe') else x[3]+'_03_')+x[4] for x in t1+t2]))
    P=V0+(Y-V)+(hy-V0)+(fy-V0); N=vnorm(P,T); Z=zones(sex,G,P,N,T); Z['N']=N
    out['claw']=(rooted(cp,len(t1+t2),P,N)/100).astype('f4')
    # horn on the head and nape, then along the tail
    skin=frill.Skin(P-c*100,T,near); skin.high=bool(G.get('human')); lines=[] if SNAKE else frill.ridges(skin); fan=frill.frill(P-c*100,T,near,Z['masks'],skin=skin) if w and not SNAKE else None
    if fan: out.update({k:(v/100+c if k.startswith(('web_','rib_')) and k[4:] in('flat','half','open','hat') else v).astype('i4' if v.dtype.kind=='i' else 'f4') for k,v in fan.items() if k!='rib_root'}); frill.web(f'{folder}/T_KinWeb.png')
    H=[]; hp=[];hf=[];ht=[];hi=[];hm=[];hw=[];n=0
    for q,f,s,i,m in spikes(G,sex,P,N,T,Z['masks'],lines,fan): hp.append(q); hf+=[tuple(np.array(z)+n) for z in f]; ht.append(s); hi.append(np.full(len(q),i)); hm.append(np.repeat(m[None],len(q),0)); hw.append(np.full(len(q),-1.)); n+=len(q)
    TP,TF,tx,tuv,pc,d,up,sd,r,x,ln,Jt=tail_of(D,sex); at=x*ln; s_=3.5; rng=np.random.default_rng(5); TN=unit(TP-np.stack([np.interp(tx,x,pc[:,a]) for a in range(3)],1)); tm=tail_masks(TP,tx,up,pc,TN)
    while s_<ln*.93 and not SNAKE:
        f=s_/ln; o=lambda a:np.array([np.interp(s_,at,a[:,k]) for k in range(3)]); L=(.95 if w else 1.45)*(1.25-1.0*f)*rng.uniform(.9,1.1); u_=unit(o(up)); q,fc,s=horn(o(pc)+u_*np.interp(s_,at,r)*1.17,u_,o(d),L,.48*L**.6,.30,unit(o(sd))); hp.append(q); hf+=[tuple(np.array(z)+n) for z in fc]; ht.append(s); hi.append(np.full(len(q),0)); m=tm[np.argmin(((TP-(o(pc)+u_*np.interp(s_,at,r)))**2).sum(1))]; hm.append(np.repeat(m[None],len(q),0)); hw.append(np.full(len(q),f)); n+=len(q); s_+=.55*L**.55+.45
    out.update(horn=(np.vstack(hp)/100).astype('f4'),horn_f=np.array(hf),horn_t=np.concatenate(ht).astype('f4'),horn_skin=np.concatenate(hi).astype('i4'),horn_c=np.vstack(hm).astype('f4'),horn_tail=np.concatenate(hw).astype('f4'),
        tail=(TP/100).astype('f4'),tail_f=np.array(TF),tail_t=tx.astype('f4'),tail_uv=tuv.astype('f4'),tail_c=tm.astype('f4'),tail_len=ln/100,tail_bones=(Jt/100).astype('f4'))
    np.savez_compressed(f'{folder}/kin_{NAME.lower()}_{sex}.npz',**out); print(KIN,sex,'faces',len(done),'horn',len(hp),flush=True)
    # sheets
    ms=2048; uv=D['body_uv'].astype(float); tr,own,Bc=raster(uv,D['body_ls'],ms); on=own>=0; t=D['body_lv'][tr[own[on]]]; b=Bc[on]; ga=lambda q:(q[t]*(b[...,None] if q.ndim>1 else b)).sum(1)
    if w: im=np.zeros((ms,ms,4),'f4'); im[on]=ga(Z['masks']); Image.fromarray((spread(im,on).clip(0,1)*255).astype('u1')).save(f'{folder}/T_Kin{NAME}Coat.png')
    Pt=P[D['body_lv'][tr]]; q=uv[tr]; e1,e2=Pt[:,1]-Pt[:,0],Pt[:,2]-Pt[:,0]; u1,u2=q[:,1]-q[:,0],q[:,2]-q[:,0]; det=u1[:,0]*u2[:,1]-u2[:,0]*u1[:,1]; det=np.where(np.abs(det)<1e-12,1e-12,det); Tn=(e1*u2[:,1:]-e2*u1[:,1:])/det[:,None]; Bn=(e2*u1[:,:1]-e1*u2[:,:1])/det[:,None]; dd=unit(ga(Z['d'])); k=own[on]; f=np.c_[(dd*unit(Tn[k])).sum(1),(dd*unit(Bn[k])).sum(1)]; f/=np.maximum(np.linalg.norm(f,axis=1,keepdims=True),1e-6); im=np.zeros((ms,ms,4),'f4'); im[...,:2]=.5; hy_=ga(G['Y'])*[1,1,1]; hy_[:,0]=np.abs(hy_[:,0]); pit=ss(.36,.24,np.linalg.norm((hy_-G['noseat'])*[1,.72,1.15],axis=1))*(ga(near.astype(float))>.5); im[on]=np.c_[f*.5+.5,np.maximum(ga(Z['bare']),pit),ga(Z['shade'])*(pit<.5)]; Image.fromarray((spread(im,on).clip(0,1)*255).astype('u1')).save(f'{folder}/T_Kin{NAME}Fur_{sex}.png')
    if size: Image.fromarray(sheet(sex,G,P,T,Z,size,scan_scales(G,sex) if SNAKE else raised((lambda Q,NQ:np.zeros(len(Q))) if G.get('human') else scan_relief(G,sex),lines,G,1.35 if G.get('human') else 1.))).save(f'{folder}/T_Kin{NAME}Scales_{sex}.png',compress_level=6)
    return G
def over_eye(G,Y,gap=.12):
    "lids slide over the eyeball, which looks out sideways"
    Y=Y.copy(); vis=G['vis']
    for sg,(m,R) in zip((1,-1),G['balls']):
        Rz=G['Rz'] if sg>0 else np.diag([-1.,1,1])@G['Rz']@np.diag([-1.,1,1]); r=np.array([R,R*.86,R]); p=((Y-m)@Rz)/r; rho=np.linalg.norm(p,axis=1); lim=1+gap/R; k=G['near']&(rho<lim)&(rho>.55)&(p[:,1]<.35)&(vis>.045); w=ss(.55,.75,rho)[:,None]; Y=np.where(k[:,None],Y*(1-w)+w*(m+(p/np.maximum(rho,1e-6)[:,None]*lim*r)@Rz.T),Y)
    return Y
if __name__=='__main__':
    a=sys.argv[1:]; [write(s,a[0],int(a[2]) if len(a)>2 else 4096) for s in(a[1].split(',') if len(a)>1 else ('CreatorFemale','CreatorMale'))]
