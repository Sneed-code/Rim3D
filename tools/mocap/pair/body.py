"""Dressed MakeHuman bodies of any height and build, for previews in the cloud (setup.sh fetches the CC0 data)."""
import gzip, json, re
import numpy as np
from paths import REPO, WORK
D=WORK+'/mh/usr/share/makehuman/data/'
B=np.load(D+'3dobjs/base.npz'); T=np.load(D+'targets.npz'); RIG=json.load(open(D+'rigs/game_engine.mhskel')); WR=json.load(open(D+'rigs/default_weights.mhw'))['weights']
def tri(v,a,b,c): return {a:max(0,1-2*v),b:1-abs(2*v-1),c:max(0,2*v-1)}
def topo(R):
    ix=R['fgidx']; g=R['fgstr'].tobytes(); n=[g[ix[i]:(ix[i+1] if i+1<len(ix) else len(g))].decode() for i in range(len(ix))]
    return R['fvert'].astype(int),R['fuvs'].astype(int),R['texco'],np.array(n)[R['group']]
def coords(gender,muscle,weight,height,prop,cup,race='caucasian',extra=()):
    c=B['coord'].astype('f8').copy()
    def add(n,w):
        if w>1e-4 and n+'.index' in T.files: c[T[n+'.index']]+=T[n+'.vector']*(w*1e-3)
    G={'female':1-gender,'male':gender}; M=tri(muscle,'minmuscle','averagemuscle','maxmuscle'); W=tri(weight,'minweight','averageweight','maxweight')
    H=tri(height,'minheight','','maxheight'); C=tri(cup,'mincup','averagecup','maxcup')
    for g,gw in G.items():
        add(f'targets/macrodetails/{race}-{g}-young',gw)
        for m,mw in M.items():
            for w,ww in W.items():
                k=gw*mw*ww
                add(f'targets/macrodetails/universal-{g}-young-{m}-{w}',k)
                for h,hw in H.items():
                    if h: add(f'targets/macrodetails/height/{g}-young-{m}-{w}-{h}',k*hw)
                add(f'targets/macrodetails/proportions/{g}-young-{m}-{w}-idealproportions',k*max(0,2*prop-1))
                add(f'targets/macrodetails/proportions/{g}-young-{m}-{w}-uncommonproportions',k*max(0,1-2*prop))
                if g=='female':
                    for q,qw in C.items(): add(f'targets/breast/{g}-young-{m}-{w}-{q}-averagefirmness',k*qw)
    return c
BONES=[]; 
def _order():
    b=RIG['bones']; out=[]
    def go(n):
        out.append(n)
        for k in b:
            if b[k]['parent']==n: go(k)
    go('Root'); return out
BONES=_order(); PAR=[-1 if RIG['bones'][n]['parent'] is None else BONES.index(RIG['bones'][n]['parent']) for n in BONES]
def _weights():
    n=len(B['coord']); W=np.zeros((n,len(BONES)),'f4')
    for i,b in enumerate(BONES):
        r=RIG['bones'][b]; refs=r.get('weights_reference') or r.get('reference') or []
        for q in refs:
            for v,w in WR.get(q,[]): W[int(v),i]+=w
    s=W.sum(1); c=B['coord'].astype(float); z=np.nonzero(s<1e-6)[0]; ok=np.nonzero(s[:13378]>=1e-6)[0]
    for i in z: W[i]=W[ok[((c[ok]-c[i])**2).sum(1).argmin()]]
    return W/W.sum(1,keepdims=True)
WB=_weights()
MOUTH=[json.load(open(D+'rigs/default.mhskel'))['joints'][k] for k in('oris01____tail','oris05____tail')]  # the lower lip's middle, the upper one's
to=lambda c:np.stack([c[...,0],-c[...,2],c[...,1]],-1)*.1
def mhclo(p):
    V=[];S={};dele=[];mode=None;mat=None
    for l in open(p):
        t=l.split()
        if not t or t[0]=='#': continue
        if t[0]=='verts': mode='v';continue
        if t[0]=='delete_verts': mode='d';continue
        if t[0]=='material': mat=t[1];continue
        if t[0] in('x_scale','y_scale','z_scale'): S[t[0][0]]=(int(t[1]),int(t[2]),float(t[3]));continue
        if mode=='v' and re.match(r'^-?\d',t[0]):
            V.append([float(x) for x in t] if len(t)>1 else [float(t[0]),0,1,1,0,0,0,0,0])
        elif mode=='d' and re.match(r'^\d',t[0]):
            i=0
            while i<len(t):
                if i+2<len(t) and t[i+1]=='-': dele+=range(int(t[i]),int(t[i+2])+1); i+=3
                else: dele.append(int(t[i])); i+=1
    return np.array(V),S,dele,mat
def fit(kind,name,c,file=None):
    d=D+f'{kind}/{name}/'; V,S,dele,mat=mhclo(d+(file or name)+'.mhclo'); idx=V[:,:3].astype(int); w=V[:,3:6]; o=V[:,6:9].copy()
    for a,k in enumerate('xyz'):
        if k in S: p,q,s=S[k]; o[:,a]*=abs(c[p,a]-c[q,a])/s
    v=(c[idx]*w[...,None]).sum(1)+o; W=(WB[idx]*w[...,None]).sum(1); W=np.clip(W,0,None); W/=W.sum(1,keepdims=True)
    R=np.load(d+(file or name)+'.npz'); f,uv,tc,g=topo(R); return dict(v=to(v),W=W,f=f,uv=uv,tc=tc,dir=d,name=file or name),dele
def build(sex,shares):
    """The game's body builds (assets/mh_builds, body-builds.md) added up: {'massive': .85, 'obese': .75}."""
    d=np.zeros((len(B['coord']),3))
    for n,w in shares.items():
        r=np.array([[float(x) for x in l.split()] for l in gzip.open(f'{REPO}/assets/mh_builds/{sex}_{n}.target.gz','rt') if l[:1].isdigit()]); d[r[:,0].astype(int)]+=r[:,1:]*w
    return d
def girth(b): return (1+1.6*b['obese'] if 'obese' in b else 0)+.8*b.get('massive',0)  # colony::bodyGirth
def body(h=1.0,skin='young_lightskinned_male_diffuse.png',hair='short02',clothes=(),shoes=None,hue=None,builds=None,**mac):
    """h: the game's height (times 1.80 m). builds: they move the skin and what lies on it, never a joint, as in the game."""
    c=coords(**mac); bv=c[:13380]; k=18.0*h/(c[:13378,1].max()-c[:13378,1].min()); low=c[:13378,1].min()*k; c=c*k; c[:,1]-=low; still=c
    if builds: c=c+build('m' if mac['gender']>.5 else 'f',builds)*k
    F,U,TC,G=topo(B); parts=[]; gone=set()
    for n in list(clothes)+([shoes] if shoes else []):
        p,d=fit('clothes',n,c); p['hue']=hue if n in clothes else None; parts.append(p); gone|=set(d)
    dn=np.zeros(len(c),bool); dn[list(gone)]=True
    m=(G=='body')&~dn[F].all(1)
    parts.insert(0,dict(v=to(c),W=WB,f=F[m],uv=U[m],tc=TC,dir=D+'skins/textures/',name='skin',tex=D+'skins/textures/'+skin))
    p,_=fit('hair',hair,c); parts.append(p)
    p,_=fit('eyes','low-poly',c); p['W']=np.eye(len(BONES),dtype='f4')[[BONES.index('head')]*len(p['v'])]; p['tex']=D+'eyes/materials/brown_eye.png'; parts.append(p)
    p,_=fit('eyebrows','eyebrow001',c); p['W']=np.eye(len(BONES),dtype='f4')[[BONES.index('head')]*len(p['v'])]; parts.append(p)
    J={b:(to(np.mean([still[i] for i in RIG['joints'][RIG['bones'][b]['head']]],0)),to(np.mean([still[i] for i in RIG['joints'][RIG['bones'][b]['tail']]],0))) for b in BONES}
    return dict(parts=parts,lips=to(np.mean([c[q].mean(0) for q in MOUTH],0)),head=np.array([J[b][0] for b in BONES]),tail=np.array([J[b][1] for b in BONES]),h=h,girth=girth(builds) if builds else max(-1,min(1,2*mac['weight']-1)))
