"""The town's motions on men and women with what they hold, by the game's own rules (Carried.cpp, PairFit.cpp): a rough film.
  PAIR_WORK=... TOWN_PACK=<pack folder> blender -b -P tools/townlife/film.py -- [still N] <out folder> scene..."""
import ctypes, json, math, os, subprocess, sys
HERE=os.path.dirname(os.path.abspath(__file__)); REPO=os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0,REPO+'/tools/mocap/pair')
from rule import *
import rule, rend as R, bpy
from mathutils import Matrix
PACK=os.environ.get('TOWN_PACK','/tmp/w/pack'); SIM=REPO+'/game/Plugins/ColonySim'; S=SIM+'/Source/ColonySim'; SO=WORK+'/carry.so'
if not os.path.exists(SO) or os.path.getmtime(SO)<max(os.path.getmtime(f) for f in(S+'/Private/Carried.cpp',S+'/Private/HandHolds.cpp',HERE+'/carry_api.cpp')):
    subprocess.check_call(['g++','-std=c++20','-O2','-shared','-fPIC','-I'+S+'/Public','-isystem',SIM+'/ThirdParty','-isystem',SIM+'/ThirdParty/entt','-isystem',SIM+'/ThirdParty/nlohmann',
        *[f'{S}/Private/{n}.cpp' for n in('Carried','HandHolds','ArmPose','Defs')],HERE+'/carry_api.cpp','-o',SO])
K=ctypes.CDLL(SO); vp=ctypes.c_void_p; cs=ctypes.c_char_p
K.cr_new.restype=K.cr_ground.restype=vp; K.cr_name.restype=cs; K.cr_lies.restype=d_
K.cr_lay.argtypes=[vp,cs,DP]; K.cr_clear.argtypes=[vp]; K.cr_span.argtypes=[vp,cs,i_,d_,d_,i_,i_,cs,DP,i_,i_]
K.cr_grip.argtypes=[vp,vp,vp,DP,d_,i_,d_,i_,d_,DP]; K.cr_step.argtypes=[vp,vp,vp,DP,d_,i_,d_,d_,i_,i_,d_,DP]; K.cr_lying.argtypes=[vp,d_,DP]
NK=K.cr_read((REPO+'/data').encode()); FPS=int(os.environ.get("FILM_FPS","12"))
TOOLS=json.load(open(REPO+'/data/defs/Rules/WorkTools.json'))[0]['motionTools']
MIR=np.array([1,-1,1.])*100
def bearer(bo,D,X):
    z=bo['h']; p=lambda n:X[I[n]]; u=lambda v:v/np.linalg.norm(v); out=[]
    for s in 'rl': out+=[p(f'{n}_{s}') for n in('hand','index_01','index_02','index_03','middle_01','middle_02','pinky_01','thumb_03')]
    wide=1+.5*max(0,bo['girth']); up=u(p('head')-p('neck_01')); tr=u(p('neck_01')-p('pelvis')); side=u(p('thigh_r')-p('thigh_l'))
    out+=[p('head')+up*.19*z]+[p('upperarm_'+s)+tr*.065*z*wide for s in 'rl']+[p('thigh_r')+side*.07*z*wide+tr*.09*z,p('thigh_l')-side*.07*z*wide+tr*.09*z]
    out=[q*MIR for q in out]; a=np.cross(p('upperarm_r')-p('upperarm_l'),tr)*-1; a=a if a@(D[I['spine_03']]@[0,-1,0])>0 else -a; out.append(a*[1,-1,1]/np.linalg.norm(a))
    h=D[I['head']]; out+=[(p('head')+h@(bo['lips']-bo['head'][I['head']]))*MIR,h@[0,-1,0]*[1,-1,1]]; return np.concatenate(out).astype('f8')
class Hands:
    """One person's things."""
    def __init__(s): s.c=K.cr_new(); s.serial=0
    def take(s,motion,side='things'):
        s.serial+=1; K.cr_clear(s.c); s.length=(clip(MOT[motion]['clip']).L-1)/30
        for t in MOT[motion].get(side,[]):
            th=np.array(t.get('throws',[0]),'f8'); g=lambda k,o:o.index(t.get(k,o[0]))
            K.cr_span(s.c,t['thing'].encode(),g('by',['right','left','both']),t.get('from',0),t.get('to',0),g('source',['belt','goods','ground','partner']),g('end',['belt','goods','ground','stay','partner']),t.get('hold','').encode(),th,len(t.get('throws',[])),t.get('first')!='left')
    def step(s,ground,body,on,t,leaves=0,partner=None):
        o=np.zeros(12*8); n=K.cr_step(s.c,ground,partner.c if partner else None,bearer(*body),body[0]['h'],int(on),t,s.length,s.serial,leaves,1/FPS,o); return [(s,)+tuple([int(r[1])]+[r]) for r in o[:12*n].reshape(-1,12)]
    def grip(s,ground,body,on,t,leaves=0,holder=None):
        """The body with its hands at what it carries, by the game's rule; `gap`: cm from each palm (or finger pads) to where it belongs."""
        o=np.zeros(28); q=bearer(*body); K.cr_grip(s.c,ground,(holder or s).c,q,body[0]['h'],int(on),t,int(leaves==2),1/FPS,o); bo,D,X=body; goal=np.zeros(26); s.gap=[]
        f=q[63:66]*[1,-1,1]; right=np.cross(f,[0,0,1])
        for i,sd in enumerate('lr'):
            r=o[14*i:14*i+14]; w=r[1:4]/MIR; fi,pa=r[5:8]*[1,-1,1],r[8:11]*[1,-1,1]
            if r[0]>0 and not r[4]: fi=X[I['middle_01_'+sd]]-X[I['hand_'+sd]]; fi=fi/np.linalg.norm(fi); th=X[I['index_01_'+sd]]-X[I['pinky_01_'+sd]]; pa=np.cross(fi,th)*(1 if sd=='l' else -1); pa/=np.linalg.norm(pa)
            out=right*(1 if sd=='r' else -1); goal[13*i:13*i+13]=np.concatenate([[r[0]],w,fi,pa,np.array([0,0,-1])+.55*out-.15*f])
        D,X=arms(bo,D,X,f,right,goal); new=(bo,D,X); b=bearer(*new); z=bo['h']
        for i,sd in enumerate('lr'):
            r=o[14*i:14*i+14]; h=b[24*(1-i):24*(1-i)+24].reshape(8,3); th=h[1]-h[6]; fi=h[4]-h[0]; fi/=np.linalg.norm(fi); pa=np.cross(fi,th); pa*=(-1 if sd=='l' else 1)/np.linalg.norm(pa); pa=pa if r[4]==0 or pa@r[8:11]>0 else -pa
            at=h[0]+fi*7*z+pa*2*z if r[4] else (h[3]+h[5])/2; s.gap.append((round(float(r[0]),2),round(float(np.linalg.norm(at-r[11:14])),1)))
            if r[4]==2:  # the fingers round the handle
                fi,pa=fi*[1,-1,1],pa*[1,-1,1]
                for n in('index','middle','ring','pinky'):
                    for j in(1,2,3): D,X=turn(bo,D,X,f'{n}_0{j}_{sd}',rot(np.cross(fi,pa),r[0]*(45,65,40)[j-1]))
                new=(bo,D,X)
        return new
def near(R3): U,_,V=np.linalg.svd(R3); return U@V
def mix(a,b,t):  # two poses of one body
    if t<=0: return a
    if t>=1: return b
    t=t*t*(3-2*t); D=np.array([near(x*(1-t)+y*t) for x,y in zip(a[1],b[1])]); hip=a[2][I['pelvis']]*(1-t)+b[2][I['pelvis']]*t; return (a[0],D,fk(a[0],D,hip))
_R={}
def solo(bo,motion,t,at,yaw):
    """The pose at clip second `t`, standing at `at` and looking `yaw` degrees to the left of the camera."""
    k=(id(bo),MOT[motion]['clip']); _R.setdefault(k,Retarget(bo,clip(k[1]))); D,X=_R[k].at(t*30); return (bo,*place(D,X,(*at,0),math.radians(yaw)))
def standing(bo,at,yaw):
    """Standing with the arms down."""
    H=bo['head']; D=np.array([np.eye(3)]*len(BONES)); X=fk(bo,D,H[I['pelvis']]-np.array([*H[I['pelvis']][:2],0]))
    for s_,q in(('l',1),('r',-1)):
        D,X=turn(bo,D,X,'upperarm_'+s_,between(X[I['lowerarm_'+s_]]-X[I['upperarm_'+s_]],np.array([q*.17,.06,-1]))); D,X=turn(bo,D,X,'lowerarm_'+s_,between(X[I['hand_'+s_]]-X[I['lowerarm_'+s_]],np.array([q*.07,-.2,-1])))
    return (bo,*place(D,X,(*at,0),math.radians(yaw)))
_M={}
def model(name):
    if name not in _M:
        f=f'{PACK}/{name}/{name}.glb'; f=f if os.path.exists(f) else f'{PACK}/{name}.glb'; a=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f); new=[o for o in bpy.data.objects if o not in a]
        bpy.context.view_layer.update(); _M[name]=[(o.data,o.matrix_world.copy()) for o in new if o.type=='MESH']
        for o in new: bpy.data.objects.remove(o)
    return _M[name]
class Props:
    """Empties with a model under them, one for each thing on show."""
    def __init__(s): s.o={}
    def begin(s): s.seen=set()
    def put(s,key,name,M):
        if key not in s.o:
            e=bpy.data.objects.new('p',None); R.sc.collection.objects.link(e)
            for me,w in model(name):
                o=bpy.data.objects.new('m',me); R.sc.collection.objects.link(o); o.parent=e; o.matrix_local=w
            s.o[key]=e
        s.o[key].matrix_world=Matrix(M.tolist()); s.seen.add(key)
    def end(s):
        for k,e in s.o.items():
            for c in e.children: c.hide_render=k not in s.seen
def matrix(r):
    x=r[5:8]*[1,-1,1]; z=r[8:11]*[1,-1,1]; M=np.eye(4); M[:3,0]=x; M[:3,2]=z; M[:3,1]=np.cross(z,x); M[:3,:3]*=r[11]; M[:3,3]=r[2:5]/MIR; return M
def lies(n): return next(K.cr_lies(k) for k in range(NK) if K.cr_name(k)==n.encode())
def toolname(kind): return TOOLS[K.cr_name(int(kind)).decode()]['visual']['mesh'].split('/')[-2]
def stand(x,y,yaw=0): a=math.radians(yaw); M=np.eye(4); M[:2,:2]=[[math.cos(a),-math.sin(a)],[math.sin(a),math.cos(a)]]; M[:2,3]=x,y; return M
# ---- the scenes: each yields, frame by frame, the bodies, the things in hands and what stands about -------------------------------
GAPS=[]
def act(who_,motion,at,yaw,t0,secs,hit=None,lead=.5,rate=1.):
    """One person at one motion: blends in from standing, and out of it again when `hit` (seconds into the scene) comes."""
    bo=who(who_); h=Hands(); h.take(motion); m=MOT[motion]; L=(clip(m['clip']).L-1)/30; rest=standing(bo,at,yaw); g=K.cr_ground()
    for i in range(int(secs*FPS)):
        s=i/FPS; t=t0+s*rate; loop=L if not m.get('once') else 99; t=t%loop if loop<99 else min(t,L); p=mix(rest,solo(bo,motion,t,at,yaw),s/lead); lose=hit is not None and s>=hit
        if lose:
            gone=s-hit; if0=solo(bo,motion,(t0+hit*rate)%loop if loop<99 else t0+hit*rate,at,yaw); p=mix(if0,rest,gone/.3)
            f=p[1][I['spine_03']]@[0,-1,0]; k=18*math.exp(-gone*4)*min(1,gone/.08); D,X=p[1],p[2]
            for b in('spine_01','spine_02'): D,X=turn(bo,D,X,b,rot(np.cross([0,0,1],f),-k))
            p=(bo,D,X)
        x=h.step(g,p,not lose and s>.12,t,2 if lose else 0); p=h.grip(g,p,not lose and s>.12,t,2 if lose else 0); GAPS.append((motion,who_,round(t,2),h.gap)); yield [p],x,g
def both(*parts):
    for fr in zip(*parts): yield [b for f in fr for b in f[0]],[x for f in fr for x in f[1]],[f[2] for f in fr]
def two(motion,a,b,at,t0=0.,secs=None,ground=None):
    d=MOT[motion]; L=min(clip(d['clip']).L,clip(d['partner']).L)/30; end=min(d.get('to',99),L-.05); t0=max(t0,d.get('from',0)); T=[[int(t['by']=='partner'),int(t['hand']=='right'),SPOTS.index(t['on']),int(t.get('side')=='right'),t['from'],t['to'],int(t.get('slides',False))] for t in d.get('touches',[])]
    rule._T[motion]=(T,L,False,d.get('closer',0)); A,B=who(a),who(b); w=Two(motion,A,B,at=at,fps=FPS); H=[Hands(),Hands()]; H[0].take(motion); H[1].take(motion,'partnerThings'); g=K.cr_ground()
    if ground: K.cr_lay(g,ground,np.concatenate([np.array([*at,lies(ground.decode())/100])*MIR,[0,1,0],[0,0,1]]).astype('f8'))
    for j in range(8): w.at_(t0)
    for i in range(int((secs or end-t0)*FPS)):
        t=min(t0+i/FPS,end); q=w.at_(t); x1=H[1].step(g,q[1],True,t,0,H[0]); x0=H[0].step(g,q[0],True,t,0,H[1]); q=[h.grip(g,b,True,t,0,H[0] if motion=='PairTownChest' else None) for h,b in zip(H,q)]; GAPS.append((motion,a,b,round(t,2),H[0].gap+H[1].gap)); yield q,x0+x1,g
def load(who_,at,yaw):
    """A basket lifted from the ground, up onto the head, and off with it."""
    bo=who(who_); h=Hands(); g=K.cr_ground(); a=math.radians(yaw); f=np.array([math.sin(a),-math.cos(a)]); k=.42*bo['h']
    K.cr_lay(g,b'HeadBasket',np.concatenate([np.array([at[0]+f[0]*k,at[1]+f[1]*k,lies('HeadBasket')/100])*MIR,[math.cos(a),-math.sin(a),0],[0,0,1]]).astype('f8'))
    h.take('TownTakeBasket'); L=(clip('PickUpLoad').L-1)/30; C=clip('CarryOnHead'); n=int(L*FPS); last=None
    for i in range(n): p=solo(bo,'TownTakeBasket',i/FPS,at,yaw); last=p; x=h.step(g,p,True,i/FPS); p=h.grip(g,p,True,i/FPS); GAPS.append(('take basket',who_,round(i/FPS,2),h.gap)); yield [p],x,g
    h.take('TownCarryBasket'); W=(C.L-1)/30; r=Retarget(bo,C); x0=r.at(0)[1][I['pelvis']][:2].copy()
    for i in range(int(3.4*FPS)):
        t=(i/FPS)%W; D,X=r.at(t*30); X=X-np.array([*(X[I['pelvis']][:2]*0),0]); q=(bo,*place(D,X,(*(np.array(at)+f*.95*min(1,i/FPS/.4)*max(0,i/FPS-.2)),0),a)); p=mix(last,q,i/FPS/.45); yield [p],h.step(g,p,True,t),g
SC={
 'slow':lambda:(both(two('SlowDance','man','woman',(-.9,0),secs=5.1),two('SlowDance','bigman','bigwoman',(.9,0),t0=0,secs=5.1)),[],''),
 'slow2':lambda:(both(two('SlowDance','tallman','smallwoman',(-.9,0),secs=5.1),two('SlowDance','woman','smallwoman',(.9,0),t0=0,secs=5.1)),[],''),
 'flutes':lambda:(both(act('smallwoman','TownFlute',(-1.2,0),0,0,4.),act('bigwoman','TownFlute',(0,0),15,1,4.),act('bigman','TownFlute',(1.2,0),0,2,4.,hit=3.)),[],''),
 'crates':lambda:(both(act('smallwoman','TownFetchCrate',(-1.,0),35,.5,1.4),act('bigman','TownFetchCrate',(1.,0),-20,.5,1.4)),[],''),
 'chest2':lambda:(both(two('PairTownChest','smallwoman','tallman',(0,0),secs=4.6,ground=b'Chest')),[],''),
 'square':lambda:(both(act('woman','TownJuggle',(-.75,0),12,0,6.2,hit=4.2),act('tallman','TownFlute',(.75,0),-10,.4,6.2)),[],'bigwoman'),
 'market':lambda:(both(act('man','TownSell',(-.95,.25),8,0,5.6),act('smallwoman','TownCry',(.95,0),-8,0,5.6)),[('TP_ScaleTable',stand(-.95,-.62))],''),
 'wash':lambda:(both(act('bigwoman','TownHangWash',(-.8,.05),165,0,5.8),act('bigman','TownDrawWell',(1.3,0),25,4.6,4.0)),[('TP_WashLine',stand(-.8,.86))],''),
 'basket':lambda:(both(load('woman',(-1.2,2.1),35)),[],''),
 'bread':lambda:(both(two('PairTownBread','smallwoman','bigman',(0,0))),[],''),
 'pickpocket':lambda:(both(two('PairTownPickpocket','man','bigwoman',(0,0),secs=7.)),[],''),
 'gate':lambda:(both(two('PairTownGate','tallman','woman',(0,0),secs=6.5)),[],''),
 'bar':lambda:(both(two('PairTownBar','bigman','smallwoman',(0,0),secs=7.)),[('TP_BarCounter',stand(0,0,90))],''),
 'bless':lambda:(both(two('PairTownBlessing','bigwoman','man',(0,0),secs=6.)),[],''),
 'chest':lambda:(both(two('PairTownChest','man','bigwoman',(0,0),secs=6.4,ground=b'Chest')),[],''),
}
if __name__=='__main__':
    W=sys.argv[sys.argv.index('--')+1:]; still=int(W[1]) if W[0]=='still' else 0; W=W[2:] if still else W; out=W[0]; os.makedirs(out,exist_ok=True)
    w_,s_=(960,10) if still else (768,5); R.start(w_,w_*9//16,s_); R.sc.cycles.max_bounces=2; R.room(3.2); R.cam((0,-5.2,1.5),(0,0,.95),46)
    for name in W[1:]:
        frames,things,_=SC[name](); figs={}; P=Props()
        for i,(bodies,held,grounds) in enumerate(frames):
            P.begin()
            for k,(n,M) in enumerate(things): P.put(('s',k),n,M)
            for h,id_,r in held: P.put((id(h),id_),toolname(r[0]),matrix(r))
            for j,g in enumerate(grounds if isinstance(grounds,list) else [grounds]):
                o=np.zeros(12*40)
                for q in range(K.cr_lying(g,1/FPS,o)): P.put(('g',j,q,o[12*q]),toolname(o[12*q]),matrix(o[12*q:12*q+12]))
            P.end()
            for k,b in enumerate(bodies):
                if k not in figs: figs[k]=R.Fig(b[0])
                if not still or i%still==0: figs[k].set(b[1],b[2])
            if not still or i%still==0: R.shot(f'{out}/{name}_{i:03d}.jpg')
        print('GAP',*GAPS,sep='\nGAP '); GAPS.clear()
        for f in figs.values():
            for o in f.o: bpy.data.objects.remove(o)
        for e in P.o.values():
            for c in list(e.children): bpy.data.objects.remove(c)
            bpy.data.objects.remove(e)
