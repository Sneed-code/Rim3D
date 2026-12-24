"""The no-clipping rule (game/Plugins/ColonySim Unclip.cpp, compiled here) on preview bodies."""
import ctypes, os, subprocess, sys
import numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)); REPO=os.path.abspath(HERE+'/../..'); sys.path.insert(0,REPO+'/tools/mocap/pair')
from paths import WORK
SIM=REPO+'/game/Plugins/ColonySim/Source/ColonySim'; SO=WORK+'/unclip.so'; SRC=[f'{SIM}/Private/Unclip.cpp',f'{SIM}/Private/ArmPose.cpp',HERE+'/api.cpp']
if not os.path.exists(SO) or any(os.path.getmtime(s)>os.path.getmtime(SO) for s in SRC+[f'{SIM}/Public/ColonySim/Unclip.h']):
    subprocess.check_call(['g++','-std=c++20','-O2','-shared','-fPIC','-I'+SIM+'/Public',*SRC,'-o',SO])
L=ctypes.CDLL(SO); D=np.ctypeslib.ndpointer('f8',flags='C'); N=np.ctypeslib.ndpointer('i4',flags='C'); I_=ctypes.c_int; V=ctypes.c_void_p; F=ctypes.c_double
L.uc_body.restype=V; L.uc_body.argtypes=[I_,N,D,I_,D,N,N,D]; L.uc_tubes.argtypes=[V,N,N,D]; L.uc_reset.argtypes=[V]; L.uc_fixed.argtypes=[V,ctypes.c_uint,F]; L.uc_place.argtypes=[V,D,D]
L.uc_step.argtypes=[V,D,D,ctypes.c_char_p,I_,F,I_,F,D,I_,D]; L.uc_clip.argtypes=[V,D,D,I_,I_,N,I_]; L.uc_clip.restype=F
L.uc_rise.argtypes=[V,D,D,I_,D]; L.uc_rise.restype=F
NONE=np.zeros((0,8))
class Solid:
    """A skeleton (parents, resting joints and turns) with its skin: tubes measured, limbs named."""
    def __init__(s,parent,at,points,bone,limbs,loose,turn=None):
        n=len(parent); rest=np.zeros((n,12)); rest[:,:3]=at; rest[:,3:]=np.eye(3).ravel() if turn is None else turn
        s.n=n; row=[x for l in limbs for x in [*l,-1]]+[-2]
        s.p=L.uc_body(n,np.array(parent,'i4'),rest,len(points),np.ascontiguousarray(points,'f8'),np.array(bone,'i4'),np.array(row,'i4'),np.array(loose+[0.],'f8'))
        b=np.zeros(900,'i4'); l=np.zeros(900,'i4'); t=np.zeros((900,8)); k=L.uc_tubes(s.p,b,l,t); s.bone,s.limb,s.local=b[:k].copy(),l[:k].copy(),t[:k].copy()
    def reset(s): L.uc_reset(s.p)
    def fixed(s,limbs,speed=0.): L.uc_fixed(s.p,sum(1<<i for i in limbs),speed)
    @staticmethod
    def pose(R,X): return np.ascontiguousarray(np.concatenate([X,np.transpose(R,(0,2,1)).reshape(len(X),9)],1),'f8')
    @staticmethod
    def back(P): return np.transpose(P[:,3:].reshape(-1,3,3),(0,2,1)).copy(),P[:,:3].copy()
    def tubes(s,P): t=np.zeros((len(s.bone),8)); L.uc_place(s.p,P,t); return t
    def step(s,P,others=NONE,share=1.,floor=False,dt=1/30,trunk=None,jaws=None):
        P=P.copy(); o=np.zeros(4); L.uc_step(s.p,P,np.ascontiguousarray(others,'f8'),trunk and bytes(bytearray(trunk)),len(others),share,floor,dt,o,jaws is not None,np.zeros(10) if jaws is None else np.ascontiguousarray(jaws,'f8')); return P,o
    def rise(s,P,seat,up): return L.uc_rise(s.p,s.tubes(P),np.ascontiguousarray(seat,'f8'),len(seat),np.ascontiguousarray(up,'f8'))
    def clip(s,P,others=NONE,floor=False,limbs=False):
        w=np.full(2,-1,'i4'); d=L.uc_clip(s.p,s.tubes(P),np.ascontiguousarray(others,'f8'),len(others),floor,w,limbs); return d,int(w[0]),int(w[1])
def person(b):
    """A MakeHuman body (tools/mocap/pair/body.py), clothes and all."""
    from body import BONES,PAR
    ix={n:i for i,n in enumerate(BONES)}; pts=[];bone=[]
    for p in b['parts']:
        if p['name'] in('skin',) or 'clothes' in p.get('dir',''):
            used=np.unique(p['f']); pts.append(p['v'][used]); bone.append(p['W'][used].argmax(1))
    def fold(n):  # four fingers curl as one
        q,_,sd=n.rpartition('_'); f,_,j=q.rpartition('_')
        if f in('index','ring','pinky'): return ix[f'middle_{j}_{sd}']
        return ix['hand_'+sd] if q=='thumb_01' else ix['thumb_03_'+sd] if q=='thumb_02' else ix[n]
    to=np.array([fold(n) for n in BONES]); bone=[to[b] for b in bone]
    limbs=[[ix[f'{q}_{s}'] for q in('upperarm','lowerarm','hand')] for s in 'lr']+[[ix[f'{q}_{s}'] for q in('thigh','calf','foot')] for s in 'lr']+[[ix['neck_01'],ix['head']]]
    return Solid(PAR,b['head'],np.concatenate(pts),np.concatenate(bone),limbs,[.15,.15,-.1,-.1,-.3])
