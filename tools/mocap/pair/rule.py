"""The game's own rule (PairFit.cpp, built by setup.sh) on the preview's bodies."""
import ctypes, math
import numpy as np
from paths import WORK
from body import BONES, PAR
from pose import *
from cast import *
L=ctypes.CDLL(WORK+'/pf.so'); DP=np.ctypeslib.ndpointer('f8',flags='C'); d_=ctypes.c_double; i_=ctypes.c_int
SPOTS=['None','Hand','Forearm','UpperArm','Shoulder','UpperBack','LowerBack','Chest','Belly','Thigh']
J=['pelvis','spine_03','neck_01','head']+[f'{b}_{s}' for b in('upperarm','lowerarm','hand','middle_01','thigh','calf') for s in 'lr']
def BB(bo,D,X): 
    return np.concatenate([X[[I[j] for j in J]].ravel(),[bo['h'],bo.get('girth',0)],D[I['spine_03']]@[0,-1,0]]).astype('f8').copy()
def rot(ax,deg):
    ax=np.asarray(ax,float); ax=ax/np.linalg.norm(ax); a=math.radians(deg); K=np.array([[0,-ax[2],ax[1]],[ax[2],0,-ax[0]],[-ax[1],ax[0],0]]); return np.eye(3)+math.sin(a)*K+(1-math.cos(a))*K@K
def _under(k,n): return k>=0 and (k==n or _under(PAR[k],n))
KIDS={n:[k for k in range(len(BONES)) if _under(k,n)] for n in range(len(BONES))}
def turn(bo,D,X,bone,R):
    D=D.copy(); k=KIDS[I[bone]]; D[k]=R@D[k]; return D,fk2(bo,D,X)
def fk2(bo,D,X): return fk(bo,D,X[I['pelvis']])
L.pf_find.argtypes=[DP,DP,i_,d_,i_,DP]
def find(M):
    m=who('man'); d=MOT[M]; r=d.get('rate',1); n=min(clip(d['clip']).L,clip(d['partner']).L); n=min(n,int(d.get('to',99)*30)); lp=M in('Chat','Cuddle','BackRubTable'); A=[];C=[]
    for f in range(n):
        q=pair(M,m,m,f/30/r,seat=.42 if M=='Cuddle' else None); A.append(BB(*q[0]));C.append(BB(*q[1]))
    o=np.zeros(180); k=L.pf_find(np.array(A),np.array(C),n,30.,lp,o); return o[:7*k].reshape(-1,7),n/30,lp,o[179]
_T={}
L.pf_new.restype=ctypes.c_void_p; L.pf_step.argtypes=[ctypes.c_void_p,DP,DP,i_,DP,i_,d_,d_,i_,d_,d_,DP]; L.pf_arm2.argtypes=[DP,i_,DP,DP]
def bend(bo,D,X,lean,nod,aside):
    f=D[I['spine_03']]@[0,-1,0]; f[2]=0; f/=np.linalg.norm(f); right=np.cross(f,[0,0,1])
    for b in('spine_01','spine_02'): D,X=turn(bo,D,X,b,rot(right,-lean/2))
    for b in('neck_01','head'):
        D,X=turn(bo,D,X,b,rot(right,-nod/2)); D,X=turn(bo,D,X,b,rot(f,aside/2))
    return D,X,f,right
def arms(bo,D,X,f,right,o):
    for s,sd in enumerate('lr'):
        g=o[13*s:13*s+13]; w=g[0]
        if w<=0: continue
        S,E,W=(X[I[f'{b}_{sd}']] for b in('upperarm','lowerarm','hand')); M=D[I['hand_'+sd]]; H=bo['head']; q=lambda n:H[I[n+'_'+sd]]
        rf=q('middle_01')-q('hand'); rs=q('index_01')-q('pinky_01'); rp=np.cross(rf,rs)*(1 if sd=='l' else -1); r=np.zeros(15)
        L.pf_arm2(np.concatenate([S,E,W,g[1:4],g[4:7],g[7:10],f,right]).astype('f8'),s,g[10:13].copy(),r)
        def part(R): # the joint's turn, by the goal's weight (as the game blends)
            U=np.eye(3)*(1-w)+R*w; u,_,v=np.linalg.svd(U); return u@v
        up=part(between(E-S,r[0:3]-S)); lo=part(between(W-E,r[3:6]-r[0:3])); Rh=frame(r[6:9],r[9:12],0)@frame(rf,rp,0).T
        D2=D.copy()
        for k in KIDS[I['upperarm_'+sd]]: D2[k]=up@D[k]
        for k in KIDS[I['lowerarm_'+sd]]: D2[k]=lo@D[k]
        ha=part(Rh@M.T)
        for k in KIDS[I['hand_'+sd]]: D2[k]=ha@D[k]
        D=D2; X=fk2(bo,D,X)
    return D,X
def stands(o): g=o['girth']; return o['h']*(.018*max(-1,min(1,g))+.055*max(0,min(2,g-1)))  # pairApart in PairFit.cpp
class Two:
    """The two as the game does it: each frame from the bodies drawn the frame before."""
    def __init__(s,M,a,b,at=(0,0),seat=None,fps=15):
        if M not in _T: _T[M]=find(M)
        s.M,s.a,s.b,s.at,s.seat,s.fps=M,a,b,at,seat,fps; s.F=[L.pf_new(),L.pf_new()]; s.st=[(0,0,0)]*2; s.last=None
        s.ap=(MOT[M]['apart']-_T[M][3])*(a['h']+b['h'])/2+stands(a)+stands(b)
    def at_(s,t):
        T,secs,lp,_=_T[s.M]; d=MOT[s.M]; ct=t*d.get('rate',1); ct=ct%((clip(d['clip']).L-1)/30) if lp else ct
        q=pair(s.M,s.a,s.b,t,apart=s.ap,at=s.at,seat=s.seat); T=np.array(T,'f8').reshape(-1,7)
        bent=[bend(*q[i],*s.st[i]) for i in(0,1)]; mine=[BB(q[i][0],*bent[i][:2]) for i in(0,1)]; drawn=s.last or mine; out=[]
        s.o=[]
        for i in(0,1):
            o=np.zeros(29); L.pf_step(s.F[i],mine[i],drawn[1-i],i,T,len(T),ct,secs,lp,1.,1/s.fps,o); s.st[i]=tuple(o[26:29]); s.o.append(o)
            D,X,f,r=bend(*q[i],*s.st[i]); D,X=arms(q[i][0],D,X,f,r,o); out.append((q[i][0],D,X))
        s.last=[BB(*x) for x in out]; return out
