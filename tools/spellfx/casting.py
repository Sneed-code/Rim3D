"""The casting motions (CastMotion.cpp, the game's own code) on the preview's bodies, over any clip.

  python3 tools/spellfx/casting.py check            every spell, standing, walking and running, whole and broken off, on seven bodies:
                                                 nothing jumps, the feet stay, nothing goes into anything (docs/design/no-clipping.md)
  blender -b -P tools/spellfx/casting.py -- <folder> <spell> <clip> <body> <seconds> <frames a second> [frame,frame..]     pictures

Needs PAIR_WORK (tools/mocap/pair/setup.sh) with the clips named in CLIPS, taken by tools/mocap/cmu_take.py and extract.py."""
import ctypes, math, os, subprocess, sys
import numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)); REPO=os.path.abspath(HERE+'/../..'); sys.path[:0]=[REPO+'/tools/clipping',REPO+'/tools/mocap/pair']
from paths import WORK
from body import BONES,PAR
from pose import Clip,Retarget,I
SIM=REPO+'/game/Plugins/ColonySim/Source/ColonySim'; SO=WORK+'/cast.so'; SRC=[f'{SIM}/Private/CastMotion.cpp',f'{SIM}/Private/FloatMotion.cpp',f'{SIM}/Private/ArmPose.cpp',HERE+'/cast_api.cpp']
if not os.path.exists(SO) or any(os.path.getmtime(s)>os.path.getmtime(SO) for s in SRC+[f'{SIM}/Public/ColonySim/CastMotion.h',f'{SIM}/Public/ColonySim/FloatMotion.h']):
    subprocess.check_call(['g++','-std=c++20','-O2','-shared','-fPIC','-I'+SIM+'/Public',*SRC,'-o',SO])
L=ctypes.CDLL(SO); D=np.ctypeslib.ndpointer('f8',flags='C'); N=np.ctypeslib.ndpointer('i4',flags='C'); V=ctypes.c_void_p; F=ctypes.c_double
L.cast_new.restype=V; L.cast_new.argtypes=[ctypes.c_char_p,N,D,ctypes.c_int]; L.cast_step.argtypes=[V,D,F,D]; L.cast_kick.argtypes=[V,D,D,ctypes.c_int,ctypes.c_int,F,F]; L.cast_apply.argtypes=[V,D,D,ctypes.c_int]; L.cast_float.argtypes=[V,D,F]; L.cast_grit.argtypes=[V,D,F,F,D]
CLIPS=dict(stand='40_10',walk='35_01',run='09_01'); SPEED=dict(stand=0.,walk=1.3,run=4.2)
AXES=np.array([0,-1,0, -1,0,0, 0,0,1.])  # the bodies look along -y; their right is -x
class Cast:
    def __init__(s,body):
        r=np.zeros((len(BONES),12)); r[:,:3]=body['head']; r[:,3:]=np.eye(3).ravel(); s.p=L.cast_new(' '.join(BONES).encode(),np.array(PAR,'i4'),r,len(BONES)); assert s.p; s.out=np.zeros(9)
    def step(s,dt,kind=0,on=0,power=0,swing=-1,ball=0,way=(1,0,0),go=(0,0,0),heavy=0,left=0,both=0,speed=0,more=0,armed=0):
        L.cast_step(s.p,np.array([kind,on,power,swing,ball,*way,*go,heavy,left,both,speed,more,armed],'f8'),dt,s.out); return s.out
    def air(s,dt,on=0,sinking=0,armed=0,room=10,ahead=0,right=0,up=0,left=20): L.cast_float(s.p,np.array([on,sinking,armed,room,ahead,right,up,left],'f8'),dt)
    def grit(s,dt,on,x,y,floor,room,vx,vy,gust=0.): o=np.zeros(54*9); n=L.cast_grit(s.p,np.array([on,x,y,floor,room,vx,vy],'f8'),dt,gust,o); return o[:n*9].reshape(n,9).copy()
    def kick(s,D_,X,high,share,axes=None,side=0): P=np.ascontiguousarray(np.concatenate([X,np.transpose(D_,(0,2,1)).reshape(len(X),9)],1),'f8'); L.cast_kick(s.p,AXES if axes is None else axes,P,len(P),side,high,share); return P
    def apply(s,D_,X,axes=None):
        P=np.ascontiguousarray(np.concatenate([X,np.transpose(D_,(0,2,1)).reshape(len(X),9)],1),'f8'); L.cast_apply(s.p,AXES if axes is None else axes,P,len(P)); return P
ease=lambda u:(lambda x:x*x*(3-2*x))(max(0.,min(1.,u)))
def spell(name,t,begin=.6,stop=None):
    """What the game tells the motion at that moment: the spells' own times (data/defs/Abilities). stop: broken off that long after it began."""
    q=t-begin; off=dict(on=0)
    if q<0 or (stop is not None and q>=stop): return dict(off,kind=dict(fire=0,bolt=1,cold=3,knell=4,frost=5,maw=6,blink=7,chain=8,rise=9,crush=10,halt=11,shock=12,ring=13,breath=14,roots=15,bound=16,haul=17,scream=18,blizzard=19,braced=20,shadow=22,nova=21,ward=23,cover=24,tide=25).get(name,2))
    if name=='knell':  # a fifth of a second, then three pulses a sixth apart
        if q<.2: return dict(kind=4,on=1,power=q/.2)
        k=min(2,int((q-.2)/.17)); return dict(kind=4,on=1,power=1,swing=min(1,(q-.2)/.17-k),left=k==1,more=k<2) if q<.77 else dict(off,kind=4)
    if name=='shadow':
        if q<.45: return dict(kind=22,on=1,power=q/.45)
        return dict(kind=22,on=1,power=1,swing=(q-.45)/.267) if q<.717 else dict(off,kind=22)
    if name=='nova':
        if q<.45: return dict(kind=21,on=1,power=q/.45)
        return dict(kind=21,on=1,power=1,swing=(q-.45)/.467) if q<.917 else dict(off,kind=21)
    if name=='frost':
        if q<1.: return dict(kind=5,on=1,power=min(1,q/.6))
        return dict(kind=5,on=1,power=1,swing=(q-1.)/.27) if q<1.27 else dict(off,kind=5)
    if name in ('maw','crush'):
        k=6 if name=='maw' else 10
        if q<.9: return dict(kind=k,on=1,power=q/.9)
        return dict(kind=k,on=1,power=1,swing=(q-.9)/.4) if q<1.3 else dict(off,kind=k)
    if name in ('shock','ring','breath'):
        k,a,b=dict(shock=(12,.75,.533),ring=(13,.5,.467),breath=(14,.55,.8))[name]
        if q<a: return dict(kind=k,on=1,power=q/a)
        return dict(kind=k,on=1,power=1,swing=(q-a)/b) if q<a+b else dict(off,kind=k)
    if name=='roots':
        if q<.5: return dict(kind=15,on=1,power=q/.5)
        return dict(kind=15,on=1,power=1,swing=(q-.5)/.4) if q<.9 else dict(off,kind=15)
    if name=='bound': return dict(kind=16,on=1,power=ease((q-.1)/.35)) if q<5. else dict(off,kind=16)
    if name in ('haul','blizzard'):
        k=17 if name=='haul' else 19
        if q<1.: return dict(kind=k,on=1,power=q)
        return dict(kind=k,on=1,power=1,swing=(q-1.)/.467) if q<1.467 else dict(off,kind=k)
    if name=='ward':  # a guard: two seconds, struck at .6, 1.0 and 1.5
        return dict(kind=23,on=1,power=min(1,.5*q),swing=max([0]+[1-(q-h)/.35 for h in (.6,1.,1.5) if h<=q])) if q<2.15 else dict(off,kind=23)
    if name=='cover':  # arms up under a flurry, beaten down for its last kick
        return dict(kind=24,on=1,power=float(q<.75),swing=max([0]+[1-(q-h)/.25 for h in (.17,.33,.6,.73,1.03) if h<=q])) if q<1.2 else dict(off,kind=24)
    if name=='tide':
        if q<.7: return dict(kind=25,on=1,power=q/.7)
        return dict(kind=25,on=1,power=1,swing=(q-.7)/.933) if q<1.633 else dict(off,kind=25)
    if name=='braced': return dict(kind=20,on=1,power=ease(q/4.),way=(math.cos(.4*q),math.sin(.4*q),0),armed=ARMED) if q<5. else dict(off,kind=20)
    if name=='chain':
        if q<.4: return dict(kind=8,on=1,power=q/.4)
        return dict(kind=8,on=1,power=1,swing=(q-.4)/.4) if q<.8 else dict(off,kind=8)
    if name=='rise':
        if q<.5: return dict(kind=9,on=1,power=q/.5)
        return dict(kind=9,on=1,power=1,swing=(q-.5)/.33) if q<.83 else dict(off,kind=9)
    if name=='halt':
        if q<1.1: return dict(kind=11,on=1,power=q/1.1,armed=ARMED)
        return dict(kind=11,on=1,power=1,swing=(q-1.1)/.9,armed=ARMED) if q<2. else dict(off,kind=11)
    if name=='scream':
        if q<.55: return dict(kind=18,on=1,power=q/.55)
        return dict(kind=18,on=1,power=1,swing=(q-.55)/.6) if q<1.15 else dict(off,kind=18)
    if name=='blink': return dict(kind=7,on=1,swing=q/.3) if q<.3 else dict(off,kind=7)
    if name=='fire':
        T=2.6; k=min(1,q/1.5); ball=(.09+.21*k)/.56
        if q<T: return dict(kind=0,on=1,power=k,ball=ball)
        if q<T+THROW: return dict(kind=0,on=1,power=k,ball=ball,swing=(q-T)/THROW)
        return dict(off,kind=0)
    if name=='bolt': return dict(kind=1,on=1,power=q/2.) if q<2. else dict(off,kind=1)
    if name=='cold':
        if q<.6: return dict(kind=3,on=1,power=q/.6)
        return dict(kind=3,on=1,power=1,swing=(q-.6)/.45) if q<1.05 else dict(off,kind=3)
    heavy,both=(1.,1) if name=='mind2' else (.3,0); T=3.4; k=ease(q/.5)
    if q>=T+.22: return dict(off,kind=2)
    a=.5*math.sin((q-.6)*1.5)*ease((q-.6)/.8); up=-.25+.45*ease((q-.3)/1.4); way=np.array([math.cos(a),math.sin(a),up]); way/=np.linalg.norm(way)
    go=(0,.5*1.5*math.cos((q-.6)*1.5)*5*ease((q-.6)/.8)*(1-.6*heavy),1.2*max(0,1-abs(q-1)/.7)); return dict(kind=2,on=1,power=k,way=tuple(way),go=go,heavy=heavy,both=both,swing=(q-T)/.22 if q>=T else -1)
THROW=10/30
ARMED=int(os.environ.get('ARMED','0'))  # halt: something in the right hand
LENGTH=dict(cold=4.7,fire=6.6,bolt=5.7,mind=7.2,mind2=7.2,knell=4.3,frost=4.9,maw=4.9,blink=3.9,chain=4.3,rise=4.3,crush=4.9,halt=5.2,shock=4.3,ring=4.2,breath=4.8,roots=4.4,bound=9.2,haul=5.2,scream=4.3,blizzard=5.4,braced=8.2,shadow=4.4,nova=4.4,ward=5.4,cover=4.4,tide=4.8)
class Take:
    """A clip on a body, round and round; walking and running on the spot."""
    def __init__(s,body,way): c=Clip(CLIPS[way]); s.r=Retarget(body,c); s.way=way; s.L=c.L; s.loop=s.find(c) if way!='stand' else None
    def find(s,c):  # the stretch that comes back to itself best
        best=None
        for a in range(2,c.L-14):
            for b in range(a+(12 if s.way=='run' else 26),min(c.L-3,a+(28 if s.way=='run' else 42))):
                e=np.abs(c.R[a]-c.R[b]).sum()+np.abs((c.P[a]-c.P[a,s.r.hs])-(c.P[b]-c.P[b,s.r.hs])).sum()*3
                if best is None or e<best[0]: best=(e,a,b)
        return best[1:]
    def at(s,t):
        if s.way=='stand': D_,X=s.r.at(1235-45*math.cos(t*1.05)); D0,X0=s.r.at(1190); yaw=0
        else:
            a,b=s.loop; f=(t*30)%(b-a); D_,X=s.r.at(a+f); w=ease((f-(b-a)+5)/5)
            if w>0:
                D2,X2=s.r.at(a+f-(b-a)); X2=X2+[X[0,0]-X2[0,0],X[0,1]-X2[0,1],0]; U=D_*(1-w)+D2*w; u,_,v=np.linalg.svd(U); D_=u@v
                from pose import fk
                hip=X[I['pelvis']]*(1-w)+(X2[I['pelvis']])*w; X=fk(s.r.b,D_,hip)
        h=X[I['pelvis']].copy(); h[2]=0; f=np.cross(X[I['thigh_l']]-X[I['thigh_r']],[0,0,1.])
        if s.way=='stand': f=np.cross(X0[I['thigh_l']]-X0[I['thigh_r']],[0,0,1.])
        else:
            a,b=s.loop; g=s.r.c.P[b][s.r.hs]-s.r.c.P[a][s.r.hs]; f=np.array([g[0],g[1],0.])
        y=math.atan2(f[1],f[0])+math.pi/2; c,q=math.cos(-y),math.sin(-y); R=np.array([[c,-q,0],[q,c,0],[0,0,1]]); X=(X-h)@R.T; D_=R@D_
        if s.way=='stand': h0=X0[I['pelvis']].copy(); h0[2]=0; X=X+(h-h0)@R.T
        z=min(X[I['ball_l']][2]-s.r.b['head'][I['ball_l']][2],X[I['ball_r']][2]-s.r.b['head'][I['ball_r']][2])
        return D_,X-np.array([0,0,z if s.way!='run' else max(z-.03,min(z,0))])
def play(body,name,way,fps=30,stop=None,seconds=None,clear=True):
    from rule import person
    k=Cast(body); T=Take(body,way); s=person(body) if clear else None; out=[]
    gone=0.; pace=1.
    for i in range(int((seconds or LENGTH[name])*fps)):
        t=i/fps
        # the shockwave holds its caster back while it is drawn (windUp in data/defs/Abilities): their steps go slower with them
        pace+=((.15 if name=='shock' and .6<=t<(1.35 if stop is None else min(1.35,.6+stop)) else 1.)-pace)*(1-math.exp(-14./fps)); gone+=pace/fps
        for j in range(2): o=k.step(.5/fps,speed=SPEED[way]*pace,**spell(name,t+(j-1)*.5/fps,stop=stop))
        D_,X=T.at(gone if name=='shock' else t); P0=np.concatenate([X,np.transpose(D_,(0,2,1)).reshape(len(X),9)],1); P=k.apply(D_,X); raw=P
        if s: P=s.step(P,dt=1/fps)[0]
        out.append((np.ascontiguousarray(P0),P,raw,o.copy(),s))
    return out
def flame(P,o):
    """The middle of the fire, as USpellSubsystem::PlaceHand has it: on the drawn hand, as far as the arm is the spell's."""
    arm=sum(np.linalg.norm(P[I[a],:3]-P[I[b],:3]) for a,b in(('lowerarm_r','upperarm_r'),('hand_r','lowerarm_r'))); d=(o[:3]-o[6:9])*arm*o[5]
    return P[I['hand_r'],:3]+np.array([-d[1],-d[0],d[2]])
BODIES=['smallwoman','man','bigman','bigwoman','giant','giantobese','obesewoman']
STOPS=(None,.25,.9,1.7,1.93)
def one(a):
    from cast import who
    k,name,way,stop=a; R=play(who(k),name,way,stop=stop,fps=60); X0=np.array([r[0][:,:3] for r in R]); X1=np.array([r[2][:,:3] for r in R]); feet=[I[x] for x in('foot_l','foot_r','ball_l','ball_r')]
    # what the casting adds, seen from the hips: the most any joint is thrown about from one frame to the next (m/s2)
    add=(X1-X1[:,[I['pelvis']]])-(X0-X0[:,[I['pelvis']]]); mine=[I[x] for x in('spine_03','head','lowerarm_l','lowerarm_r','hand_l','hand_r','calf_l','calf_r')]
    step=np.linalg.norm(np.diff(X1-X0,axis=0),axis=2)[:,mine]; jerk=np.linalg.norm(np.diff(add,2,axis=0),axis=2)[:,mine]
    # a foot may step, off the ground; what it moves on the ground is sliding
    U=(X1-X0)[:,feet[2:]]; slid=float((np.linalg.norm(np.diff(U[...,:2],axis=0),axis=2)*(np.maximum(U[1:,:,2],U[:-1,:,2])<.01)).sum(0).max()) if way=='stand' or name=='shock' else 0. if name=='halt' else float(np.linalg.norm(U,axis=2).max())  # halt takes them off the ground on purpose  # the shockwave stamps, walking too
    deep=[]
    for P0,P,_,_,s in R: deep.append((s.clip(P)[0],s.clip(P0)[0]))
    deep=np.array(deep); more=np.maximum(0,deep[:,0]-np.maximum(deep[:,1],0)); w=np.unravel_index(jerk.argmax(),jerk.shape)
    return dict(run=f'{name} {way} {k}'+('' if stop is None else f' broken off at {stop}'),feet=max(slid,float(-(X1-X0)[:,feet,2].min())),step=float(step.max()),jerk=float(jerk.max()),where=f"{BONES[mine[w[1]]]} at {w[0]/60:.2f}",end=float(np.linalg.norm(X1[-1]-X0[-1],axis=1).max()),deep=float(deep[:,0].max()),often=float((more>.02).mean()))
MOST=dict(feet=.03,step=.24,jerk=.06,end=.01)  # metres; at 60 frames a second a thrown hand itself does 0.2 a frame
def check(names):
    from multiprocessing import Pool
    runs=[(k,n,w,s) for k in BODIES for n in LENGTH for w in CLIPS for s in STOPS if (not names or n in names) and (s is None or k in('smallwoman','giantobese'))]
    from cast import who
    for k in BODIES: who(k)  # before the pool: its files are read bit by bit
    with Pool(4) as p: R=p.map(one,runs,chunksize=2)
    bad=0
    for r in R:
        why=[f"{k} {r[k]:.3f}" for k,m in MOST.items() if r[k]>m]+([f"goes into itself {100*r['often']:.0f}% of the frames ({100*r['deep']:.1f} cm)"] if r['often']>.02 else [])
        if why: bad+=1; print('FAIL',r['run'],'|',', '.join(why),'|',r['where'])
    m=lambda k:max(r[k] for r in R); print(f"casting: {'FAILED '+str(bad) if bad else 'passed'}, {len(R)} runs; most: feet {100*m('feet'):.1f} cm, a frame {100*m('step'):.0f} cm, jerk {100*m('jerk'):.1f} cm, left at the end {100*m('end'):.2f} cm"); return bad>0
def pictures(out,name,way,who_,seconds,fps,pick=None):
    import json,bpy,rend as R; from cast import who
    b=who(who_); K=play(b,name,way,fps=60,seconds=seconds,stop=float(os.environ['STOP']) if 'STOP' in os.environ else None); W,H=(int(x) for x in os.environ.get('SIZE','640x720').split('x')); R.start(W,H,int(os.environ.get('SPP','12'))); R.room(3.2); f=R.Fig(b); from rule import Solid; back=Solid.back
    h=b['h']; cam=tuple(float(x) for x in os.environ.get('CAM','-1.9,-3.6,1.5').split(',')); to=(-.05,0,1.12*h); lens=float(os.environ.get('LENS','44')); R.cam(cam,to,lens); lamp=bpy.data.lights.new('orb','POINT'); lamp.shadow_soft_size=.15; o=bpy.data.objects.new('orb',lamp); bpy.context.scene.collection.objects.link(o); J=[]
    for i in(pick or range(int(seconds*fps))):
        q=min(int(i*60/fps),len(K)-1); P0,P,raw,m,s=K[q]; f.set(*back(P)); t=q/60; c=spell(name,t); arm=np.linalg.norm(P[I['lowerarm_r'],:3]-P[I['upperarm_r'],:3])+np.linalg.norm(P[I['hand_r'],:3]-P[I['lowerarm_r'],:3]); at=flame(P,m); on=c.get('on') and c.get('swing',-1)<.62
        kind=c['kind']; lamp.energy=0 if not on or kind==2 else 60*c['power']**1.5*(1+.12*math.sin(t*23)) if kind==0 else 25*c['power']*(.5+.5*abs(math.sin(t*61))); lamp.color=(1,.46,.13) if kind==0 else (.62,.74,1); o.location=at if kind==0 else (P[I['middle_02_r'],:3])
        p=f'{out}/{name}_{way}_{i:03d}.jpg'; R.shot(p); J.append(dict(file=p,t=t,kind=kind,on=bool(on),power=float(c.get('power',0)),at=[float(x) for x in at],hand=[float(x) for x in P[I['middle_02_r'],:3]],radius=float(c.get('ball',0))*arm,cam=cam,look=to,lens=lens,w=W,h=H))
    json.dump(J,open(f'{out}/{name}_{way}.json','w'))
if __name__=='__main__':
    if sys.argv[1:2]==['check']: sys.exit(check(sys.argv[2:]))
    a=sys.argv[sys.argv.index('--')+1:]; os.makedirs(a[0],exist_ok=True); pictures(a[0],a[1],a[2],a[3],float(a[4]),float(a[5]),[int(x) for x in a[6].split(',')] if len(a)>6 else None)
