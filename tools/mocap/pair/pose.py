"""A captured clip onto a body: the game's retarget (directions kept, hips by leg length), joints and skin."""
import numpy as np,sys
from pathlib import Path
sys.path.append(str(Path(__file__).resolve().parents[2]/'melee'))
from paths import WORK
from body import BONES,PAR
I={b:i for i,b in enumerate(BONES)}
MAP={'pelvis':'Hips','spine_01':'Spine','spine_02':'Spine1','spine_03':'Spine2','neck_01':'Neck','head':'Head'}
for s,S in(('l','Left'),('r','Right')):
    MAP|={f'clavicle_{s}':S+'Shoulder',f'upperarm_{s}':S+'Arm',f'lowerarm_{s}':S+'ForeArm',f'hand_{s}':S+'Hand',f'thigh_{s}':S+'UpLeg',f'calf_{s}':S+'Leg',f'foot_{s}':S+'Foot',f'ball_{s}':S+'ToeBase'}
    for f,F in(('thumb','Thumb'),('index','Index'),('middle','Middle'),('ring','Ring'),('pinky','Pinky')):
        for j in(1,2,3): MAP[f'{f}_0{j}_{s}']=f'{S}Hand{F}{j}'
CHILD={'clavicle':'upperarm','upperarm':'lowerarm','lowerarm':'hand','thigh':'calf','calf':'foot','foot':'ball'}
def between(a,b):
    a=a/np.linalg.norm(a);b=b/np.linalg.norm(b);v=np.cross(a,b);c=a@b
    K=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]]); return np.eye(3)+K+K@K/(1+c)
class Clip:
    def __init__(s,n):
        z=np.load(f'{WORK}/clips/{n}.npz'); s.n=[str(x) for x in z['names']]; s.P=z['P'].astype('f8'); s.R=z['R'].astype('f8'); s.R0=z['R0']; s.H0=z['H0']; s.L=len(s.P); s.name=n
def frame(a,b,c):  # a: along, b: hint
    x=a/np.linalg.norm(a); z=np.cross(x,b); z/=np.linalg.norm(z); return np.stack([x,np.cross(z,x),z],1)
class Retarget:
    def __init__(s,body,clip):
        s.b=body; s.c=clip; N={n:i for i,n in enumerate(clip.n)}; s.src=[N.get(MAP.get(b,''),-1) for b in BONES]; s.A=[]
        H=body['head']; H0=clip.H0
        for i,b in enumerate(BONES):
            A=np.eye(3); base,_,sd=b.rpartition('_')
            if s.src[i]>=0:
                if base in CHILD:
                    ch=f'{CHILD[base]}_{sd}'; A=between(H[I[ch]]-H[i],H0[N[MAP[ch]]]-H0[s.src[i]])
                    if base in('foot',): A=np.eye(3)
                elif base=='hand' or base[:-3] in('index','middle','ring','pinky','thumb'):
                    g=lambda P,q:(P[q('middle_01_')]-P[q('hand_')],P[q('index_01_')]-P[q('pinky_01_')])
                    t=g(H,lambda x:I[x+sd]); o=g(H0,lambda x:N[MAP[x+sd]]); A=frame(*o,0)@frame(*t,0).T
                    if base[:-3] in('index','middle','ring','pinky'):
                        nx=f'{base[:-1]}{int(base[-1])+1}_{sd}'
                        if nx in I: A=between(A@(H[I[nx]]-H[i]),H0[N[MAP[nx]]]-H0[s.src[i]])@A
                        else: A=s.A[I[f'{base[:-1]}2_{sd}']]
            s.A.append(A)
        hs=N['Hips']; s.k=H[I['pelvis']][2]/H0[hs][2]; s.hs=hs
        s.leg=(H[I['thigh_l']][2]-H[I['foot_l']][2])/(H0[N['LeftUpLeg']][2]-H0[N['LeftFoot']][2])
        s.foot=(N['LeftFoot'],N['RightFoot'])
    def at(s,f,hang=True):
        """World rotations of each bone (from its rest) and joint positions; about the clip's own origin."""
        c=s.c; f=max(0,min(c.L-1,f)); i=int(f); j=min(i+1,c.L-1); u=f-i
        def rot(k): 
            R=c.R[i,k]*(1-u)+c.R[j,k]*u; U,_,V=np.linalg.svd(R); return U@V
        D=[None]*len(BONES)
        for n in range(len(BONES)):
            k=s.src[n]
            D[n]=(rot(k)@c.R0[k].T@s.A[n]) if k>=0 else (np.eye(3) if PAR[n]<0 else D[PAR[n]])
        P=c.P[i]*(1-u)+c.P[j]*u; hip=P[s.hs]*s.k; hip[2]=P[s.hs][2]*s.k
        D=np.array(D); X=fk(s.b,D,hip)
        if not hang: return D,X  # as recorded
        from shoulders import ease  # as in the game, straight after the retarget: nobody hunches, no shoulder sinks
        return ease(s.b['head'],D,X)
def fk(body,D,hip):
    H=body['head']; X=np.zeros_like(H); ip=I['pelvis']
    for n in range(len(BONES)):
        if n==ip: X[n]=hip
        elif PAR[n]<0: X[n]=hip*[1,1,0]
        else: X[n]=X[PAR[n]]+D[PAR[n]]@(H[n]-H[PAR[n]])
    return X
def place(D,X,at,yaw):
    c,s=np.cos(yaw),np.sin(yaw); R=np.array([[c,-s,0],[s,c,0],[0,0,1]]); return R@D,X@R.T+np.array([at[0],at[1],at[2] if len(at)>2 else 0])
def skin(body,D,X,parts=None):
    H=body['head']; out=[]
    for p in body['parts']:
        v=np.zeros_like(p['v'])
        for n in np.nonzero(p['W'].max(0)>1e-4)[0]:
            w=p['W'][:,n]; m=w>1e-4; v[m]+=w[m,None]*((p['v'][m]-H[n])@D[n].T+X[n])
        out.append(v)
    return out
