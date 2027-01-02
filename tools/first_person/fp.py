"""The game's own first person rule (FirstPersonView.cpp) on a gun of Astra's and a cloud body: numbers only, no pictures.
Frames as in FirstPersonView.h: x ahead, y right, z up, cm. See docs/design/first-person.md."""
import ctypes, glob, json, math, os, subprocess, sys
import numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)); REPO=os.path.abspath(HERE+'/../..'); WORK=os.environ.get('FP_WORK','/root/work/fp'); os.makedirs(WORK,exist_ok=True)
sys.path.insert(0,REPO+'/tools/mocap/pair')
from body import BONES
I={b:i for i,b in enumerate(BONES)}
SNAP=.12; LEAVE=.3
smooth=lambda a,b,x:(lambda t:t*t*(3-2*t))(min(1,max(0,(x-a)/max(b-a,1e-6))))

# ---- the rule, built from the game's own source
def lib():
    P=REPO+'/game/Plugins/ColonySim'; S=P+'/Source/ColonySim/Private/'; src=[HERE+'/api.cpp',S+'FirstPersonView.cpp',S+'ArmPose.cpp',S+'Defs.cpp']; hd=glob.glob(P+'/Source/ColonySim/Public/ColonySim/*.h')
    so=WORK+'/fp.so'
    if not os.path.exists(so) or os.path.getmtime(so)<max(os.path.getmtime(f) for f in src+[h for h in hd if 'FirstPerson' in h or 'Recoil' in h or 'ArmPose' in h]):
        subprocess.run(['g++','-std=c++20','-O2','-shared','-fPIC',f'-I{P}/Source/ColonySim/Public',f'-I{P}/ThirdParty',*src,'-o',so+f'.{os.getpid()}'],check=True); os.replace(so+f'.{os.getpid()}',so)
    L=ctypes.CDLL(so); L.fp_defs.restype=L.fp_name.restype=ctypes.c_char_p; L.fp_open.restype=ctypes.c_void_p; L.fp_eye_back.restype=L.fp_draw.restype=ctypes.c_double
    L.fp_defs.argtypes=[ctypes.c_char_p]*2; L.fp_open.argtypes=[ctypes.c_char_p,ctypes.c_char_p,ctypes.c_int]
    L.fp_dot.argtypes=[ctypes.c_void_p,ctypes.POINTER(ctypes.c_double)]
    for f in(L.fp_one,L.fp_name,L.fp_draw,L.fp_eye_back,L.fp_close): f.argtypes=[ctypes.c_void_p]
    D=ctypes.POINTER(ctypes.c_double); N=ctypes.POINTER(ctypes.c_int)
    L.fp_off.argtypes=[ctypes.c_void_p,D]; L.fp_rest.argtypes=[ctypes.c_void_p,D,ctypes.c_double]; L.fp_step.argtypes=[ctypes.c_void_p,D,D]; L.fp_reload.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.POINTER(ctypes.c_char_p),D,N,N,N]
    return L
L=lib(); dp=lambda a:a.ctypes.data_as(ctypes.POINTER(ctypes.c_double)); ip=lambda a:a.ctypes.data_as(ctypes.POINTER(ctypes.c_int))
def defs():
    """data/defs/FirstPerson as it is now."""
    out=[]
    for f in sorted(glob.glob(REPO+'/data/defs/FirstPerson/*.json')): out+=json.load(open(f))
    for d in out:
        own(d['defName'],d)
        if d['defName'] in GUNS and d.get('sight'): GUNS[d['defName']]['sight']=d['sight']
    e=L.fp_defs(b'FirstPerson',json.dumps(out).encode()).decode()
    if e: raise SystemExit('defs: '+e)

# ---- the gun's own numbers
GUNS={g['def']:g for g in (lambda d:d.values() if isinstance(d,dict) else d)(json.load(open(REPO+'/assets/guns.json'))['guns'])}
BOWS=('Gun_ShortBow','Gun_RecurveBow','Gun_Greatbow')
for n in BOWS:  # assets/guns.json has them as their meshes lie (the arrow up z); here, as in WeaponDrawFirstPerson.cpp, the arrow is along x
    for k in('grip','sight','muzzle'): GUNS[n][k]=[GUNS[n][k][2],-GUNS[n][k][1],GUNS[n][k][0]]
RELOADS=json.load(open(REPO+'/assets/gun_reloads.json'))['guns']
def things():
    t={}
    for f in glob.glob(REPO+'/data/defs/Things/*.json'):
        for d in json.load(open(f)): t[d['defName']]=d
    return t
def zoom(gun):
    """How much of the usual narrowing of the view aiming brings."""
    f=f'{REPO}/data/defs/FirstPerson/{gun}.json'; return json.load(open(f))[0]['aim'].get('zoom',1) if os.path.exists(f) else 1
_T=None
def field(name,path):
    """A field of a thing's def, its parents' too."""
    global _T
    if _T is None: _T=things()
    d=_T.get(name)
    while d:
        v=d
        for k in path.split('.'): v=v.get(k) if isinstance(v,dict) else None
        if v is not None: return v
        d=_T.get(d.get('parent'))
    return None
def quat(q):
    x,y,z,w=q; return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
def slerp(a,b,t):
    a,b=np.array(a,float),np.array(b,float); c=a@b
    if c<0: b,c=-b,-c
    if c>.9995: r=a*(1-t)+b*t
    else: h=math.acos(min(1,c)); r=(a*math.sin(h*(1-t))+b*math.sin(h*t))/math.sin(h)
    return r/np.linalg.norm(r)
def key(ts,t):
    for i,x in enumerate(ts):
        if x>=t: return i,(1. if i==0 else (t-ts[i-1])/max(x-ts[i-1],.001))
    return len(ts)-1,1.
def place(tr,t):
    if 'p' not in tr: return np.zeros(3)
    i,s=key(tr['t'],t); p=np.array(tr['p'],float); return p[0] if i==0 else p[i-1]*(1-s)+p[i]*s
def turn(tr,t):
    if 'q' not in tr: return np.eye(3)
    i,s=key(tr['t'],t); return quat(tr['q'][0]) if i==0 else quat(slerp(tr['q'][i-1],tr['q'][i],s))
def shown(tr,t):
    on=tr.get('show',[1])[0]
    for x,s in zip(tr['t'],tr.get('show',[])):
        if x<=t+.001: on=s
    return on>.5
def own(n,d):
    """A gun with no moving parts of its own: the reload its first person def gives it."""
    if n in RELOADS and not RELOADS[n].get('own') or not d.get('steps'): return
    st=[{'s':x,'hand':h} for h,x in zip(d['steps']['hands'],d['steps']['seconds'])]
    RELOADS[n]={'own':1,'parts':{},'points':d.get('marks',{}),'clips':{},'tactical':st,'empty':st,'cycle':[]}
class Reload:
    """GunReloads.cpp: Expand and Evaluate."""
    PLANS=('tactical','empty','cycle')
    def __init__(s,gun,plan,missing=2):
        s.g=RELOADS[gun]; s.plan=s.PLANS.index(plan); s.name=plan; s.steps=[]
        for n,st in enumerate(s.g.get(plan,[])):
            if st.get('need',0)>missing: continue
            for _ in range(missing if st.get('loop') else 1): s.steps.append(dict(st,source=n))
        s.seconds=sum(x['s'] for x in s.steps); s.grip=np.array(GUNS[gun].get('offHand') or GUNS[gun].get('grip') or [0,0,0],float); s.boltpart='Bolt' if 'G_BoltHandle' in s.g['points'] and 'Bolt' in s.g['parts'] else None
    def bolt(s,st):
        h=st.get('hand')
        if not s.boltpart or h=='away' or (h not in(None,'grip') and h!='G_BoltHandle'): return False
        return h=='G_BoltHandle' or (h is not None and s.boltpart in s.g['clips'].get(st.get('clip'),{}).get('parts',{})) or (h is None and s.boltpart in s.g['clips'].get(st.get('clip'),{}).get('parts',{}))
    def hand(s,st,t):
        h=st.get('hand'); grip=h in(None,'grip','away','G_BoltHandle'); n='G_Off' if grip else h; P=s.g['points']; tr=s.g['clips'].get(st.get('clip'),{}).get('points',{}).get(n)
        if grip: return s.grip+place(tr,t)-np.array(P[n]) if tr and n in P else s.grip
        return place(tr,t) if tr else np.array(P.get(n,s.grip),float)
    def at(s,t):
        g=s.g; parts={p:(np.zeros(3),np.eye(3),p not in g.get('pose',{})) for p in g['parts']}
        def app(c,x):
            for p,tr in c.get('parts',{}).items(): parts[p]=(place(tr,x),turn(tr,x),shown(tr,x))
        if s.name=='empty' and 'FireLast' in g['clips']: app(g['clips']['FireLast'],g['clips']['FireLast']['s'])
        start=0; before=s.grip; away=False
        for i,st in enumerate(s.steps):
            x=min(max(t-start,0),st['s']); c=g['clips'].get(st.get('clip'))
            if c: app(c,min(x,c['s']))
            if t-start<=st['s'] or i+1==len(s.steps):
                sh=x/st['s']; reach=min(SNAP,st['s']) if c else st['s']; e=smooth(0,reach,x)
                if st.get('hand')=='away': at=s.hand(s.steps[i+1],0) if sh>.5 and i+1<len(s.steps) else before
                else: to=s.hand(st,x); at=to if away else before*(1-e)+to*e
                b=np.array(g['points'].get('G_BoltHandle',[0,0,0]),float)
                if s.boltpart: p,q,_=parts[s.boltpart]; b=q@b+p
                nc=g['clips'].get(s.steps[i+1].get('clip')) if st.get('hand')=='away' and i+1<len(s.steps) else None
                return dict(plan=s.plan,step=i,share=sh,hand=at,bolt=b,parts=parts,st=st,brings={p:(place(tr,0),turn(tr,0),shown(tr,0)) for p,tr in nc['parts'].items()} if nc else {})
            away=st.get('hand')=='away'
            if not away: before=s.hand(st,st['s'])
            start+=st['s']
    def give(s,h):
        n=len(s.steps); L.fp_reload(h,n,(ctypes.c_char_p*n)(*[(x.get('hand') or 'grip').encode() for x in s.steps]),dp(np.array([x['s'] for x in s.steps],float)),ip(np.array([bool(x.get('clip')) for x in s.steps],'i4')),ip(np.array([x['source'] for x in s.steps],'i4')),ip(np.array([s.bolt(x) for x in s.steps],'i4')))
CARRIED=('Magazine','Round','Clip','Belt')

# ---- the body
TOREST=np.array([[0,-1,0],[-1,0,0],[0,0,1.]])*100  # the cloud body (faces -y, metres) into the rest frame
TOBL=np.diag([.01,-.01,.01])                       # the view into Blender (x ahead)
FING=('index','middle','ring','pinky')
def rest(body):
    H=body['head']@TOREST.T; T=body['tail']@TOREST.T; r=[H[I['neck_01']]]
    for s in 'lr':
        r+=[H[I[f'{b}_{s}']] for b in('clavicle','upperarm','lowerarm','hand')]
        for f in FING+('thumb',): r+=[H[I[f'{f}_0{j}_{s}']] for j in(1,2,3)]+[T[I[f'{f}_03_{s}']]]
    return np.array(r)
class Out: pass
def mat(a): return np.array(a).reshape(3,3).T  # the three images of the axes: columns
def nock(gun):
    """Where the string holds the arrow at rest: BowNockRest of WeaponDrawBow.cpp, from the model."""
    if gun not in _NOCK:
        import look; b={n:look.boxof(gun,n) for n in('Arrow','String')}; a,s=b['Arrow'].mean(0),b['String'].mean(0); _NOCK[gun]=[float(s[0]),float(a[1]),float(a[2])]
    return _NOCK[gun]
_NOCK={}
class View:
    """One gun before one body's eyes. step(...) moves time on; its answer is what the game would draw."""
    def __init__(s,gun,body):
        s.gun=gun; g=GUNS[gun]; 
        if gun in BOWS: g['offHand']=nock(gun)  # its next arrow comes to the string
        fam=field(gun,'magazine.reload') or field(gun,'reload.family') or ''
        s.h=L.fp_open(gun.encode(),str(fam).encode(),0 if 'istol' in str(fam)+gun or 'Revolver' in gun else 1)
        if not s.h: raise SystemExit('no hold for '+gun)
        s.dot=np.zeros(3); L.fp_dot(s.h,dp(s.dot)); s.name=L.fp_name(s.h).decode(); s.body=body; r=rest(body); L.fp_rest(s.h,dp(np.ascontiguousarray(r)),body['h']); s.rest=r
        s.p=dict(grip=g.get('grip',[0,0,0]),off=g.get('offHand') or g.get('grip',[0,0,0]),sight=g['sight'],muzzle=g['muzzle'],stock=(RELOADS.get(gun,{}).get('points',{}).get('S_Stock') or [-28 if g['muzzle'][0]>35 else -8,0,2])); s.reload=None; s.t=0.
        if gun in BOWS: s.p['off']=nock(gun)
    def load(s,plan,missing=2): s.reload=Reload(s.gun,plan,missing); s.reload.give(s.h); s.t=0.; return s.reload.seconds
    def step(s,dt=1/60,aim=0,yaw=0,pitchrate=0,pitch=0,speed=0,strafe=0,sprint=0,fall=0,landed=0,drawn=1,room=1000,motion=1,shots=0,kick=1,pull=0):
        r=None
        if s.reload:
            r=s.reload.at(s.t); s.t+=dt
            if s.t>s.reload.seconds+1e-6: s.reload=None
        v=[dt,aim,yaw,pitchrate,pitch,speed,strafe,sprint,fall,landed,drawn,room,motion,shots,kick]
        for k in('grip','off','sight','muzzle','stock'): v+=list(s.p[k])
        v+=[r['plan'],r['step'],r['share'],*r['hand'],*r['bolt']] if r else [-1,0,0]+[0]*6; v+=[pull]
        o=np.zeros(500); L.fp_step(s.h,dp(np.array(v,float)),dp(o)); d=Out(); d.r=r; d.gunat=o[:3].copy(); d.gunturn=mat(o[3:12]); d.chest=mat(o[12:21]); d.neck=o[21:24].copy(); d.offon=o[24]
        d.off=(o[25:28].copy(),mat(o[28:37])); d.spot=(o[37:40].copy(),mat(o[40:49])); d.rise,d.wall=o[49],o[50]; d.arm=[]; k=51
        for _ in range(2):
            a=Out(); a.m=[mat(o[k+9*j:k+9*j+9]) for j in range(19)]; k+=171; a.shoulder,a.elbow,a.wrist=o[k:k+3].copy(),o[k+3:k+6].copy(),o[k+6:k+9].copy(); a.short,a.bent=o[k+9],o[k+10]; k+=11; d.arm.append(a)
        d.aim=aim; d.dot=s.dot if aim>.97 and not d.r else np.zeros(3); d.pull=pull*L.fp_draw(s.h); return d
    def settle(s,n=90,**k):
        for _ in range(n): d=s.step(**k)
        return d
def parts(d,gun):
    """Where each part of the gun is, in the gun's frame: (place, turn, shown). What the off hand carries stays in it."""
    if gun in BOWS:  # the arrow goes back with the string; the next one comes in the hand
        st=d.r['st'] if d.r else {}; away=st.get('hand')=='away'; on=not d.r or away and d.r['share']>.5 or d.r['step']>0 and not away; p,q=np.array([-d.pull,0,0]),np.eye(3)
        if away and on: R=d.off[1]@d.spot[1].T; p,q=R@(p-d.spot[0])+d.off[0],R@q
        return {'Arrow':(p,q,on)}
    if not d.r: return {}
    out={}; st=d.r['st']; carried=st.get('hand')=='away'
    for n,(p,q,on) in d.r['parts'].items():
        if carried and n.startswith(CARRIED):  # DrawReloadParts of WeaponDrawReload.cpp
            sh=d.r['share']
            if sh>.5 and n in d.r['brings']: p,q,on=d.r['brings'][n]; on=on and sh>=.58
            elif sh>=.42: on=False
            R=d.off[1]@d.spot[1].T; p,q=R@(p-d.spot[0])+d.off[0],R@q
        out[n]=(p,q,on)
    return out
def pose(d,body):
    """The body's bones in Blender's frame: turns from the rest pose and joint places."""
    H=body['head']; n=len(BONES); B=TOREST/100; V=TOBL*100; W=lambda M:V@M@B; at=lambda p:TOBL@p
    D=np.repeat(W(d.chest)[None],n,0); X=np.zeros((n,3)); neck=at(d.neck); X[:]=neck+(H-H[I['neck_01']])@D[0].T
    for s,(k,a) in enumerate(zip('lr',d.arm)):
        w=[W(m) for m in a.m]; c=I['clavicle_'+k]; D[c]=w[0]
        for b,m,p in(('upperarm',w[1],a.shoulder),('lowerarm',w[2],a.elbow),('hand',w[3],a.wrist)): D[I[f'{b}_{k}']]=m; X[I[f'{b}_{k}']]=at(p)
        for f,F in enumerate(FING+('thumb',)):
            for j in range(3):
                b=I[f'{F}_0{j+1}_{k}']; D[b]=w[4+f*3+j]; pr=I['hand_'+k] if j==0 else I[f'{F}_0{j}_{k}']; X[b]=X[pr]+D[pr]@(H[b]-H[pr])
    return D,X
def axisangle(R,a):
    """The share of a turn that is about the axis a, radians."""
    q=np.array([R[2,1]-R[1,2],R[0,2]-R[2,0],R[1,0]-R[0,1]])@a; return 2*math.atan2(q/2,1+np.trace(R)) if 1+np.trace(R)>1e-6 else math.pi
def rot(a,t):
    K=np.array([[0,-a[2],a[1]],[a[2],0,-a[0]],[-a[1],a[0],0]]); return np.eye(3)+math.sin(t)*K+(1-math.cos(t))*K@K
def skin(body,D,X,parts=None):
    """As the game's body, whose arms have twist bones: the forearm turns bit by bit into the hand's roll, the upper arm out of the shoulder's."""
    H=body['head']; out=[]; extra={}
    for s in 'lr':
        u,l,h,c=(I[f'{b}_{s}'] for b in('upperarm','lowerarm','hand','clavicle'))
        for b,a,z,other,back in((l,H[l],H[h],h,False),(u,H[u],H[l],c,True)):
            ax=(z-a)/np.linalg.norm(z-a); R=D[b].T@D[other]; n=np.array([R[2,1]-R[1,2],R[0,2]-R[2,0],R[1,0]-R[0,1]]); w=1+np.trace(R); t=2*math.atan2(n@ax,w); t=(t+math.pi)%(2*math.pi)-math.pi; extra[b]=(a,ax,np.linalg.norm(z-a),t,back)
    for i,p in enumerate(body['parts']):
        if parts is not None and i not in parts: out.append(None); continue
        v=np.zeros_like(p['v'])
        for n in np.nonzero(p['W'].max(0)>1e-4)[0]:
            w=p['W'][:,n]; m=w>1e-4; q=p['v'][m]-H[n]
            if n in extra:
                a,ax,ln,t,back=extra[n]; al=np.clip(q@ax/ln,0,1); th=t*((1-al)*.8 if back else al*.9); k=q@ax; per=q-k[:,None]*ax; cr=np.cross(ax,per); q=k[:,None]*ax+per*np.cos(th)[:,None]+cr*np.sin(th)[:,None]
            v[m]+=w[m,None]*(q@D[n].T+X[n])
        out.append(v)
    return out
