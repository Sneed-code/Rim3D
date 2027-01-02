"""How far the breasts move, old rule against the game's own (SoftSwing.cpp, compiled here): walk, run, stop, turn, jump.

    PAIR_CLIPS=/mnt/project-files/Mocap/clean PAIR_WORK=<scratch> blender -b -P tools/mocap/pair/extract.py -- SmokeWalk PanicRun
    PAIR_WORK=<scratch> python3 tools/softbody/swing.py

The chest's path comes from real walking and running clips; the speed along the ground is added the way the game moves a pawn.
"""
import ctypes, os, subprocess, sys
import numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)); REPO=os.path.abspath(HERE+'/../..'); sys.path.insert(0,REPO+'/tools/mocap/pair')
from paths import WORK
SIM=REPO+'/game/Plugins/ColonySim/Source/ColonySim'; SO=WORK+'/softswing.so'; SRC=[SIM+'/Private/SoftSwing.cpp',SIM+'/Private/ArmPose.cpp',HERE+'/api.cpp']
if not os.path.exists(SO) or any(os.path.getmtime(s)>os.path.getmtime(SO) for s in SRC+[SIM+'/Public/ColonySim/SoftSwing.h']):
    subprocess.check_call(['g++','-std=c++20','-O2','-shared','-fPIC','-I'+SIM+'/Public',*SRC,'-o',SO])
L=ctypes.CDLL(SO); D=np.ctypeslib.ndpointer('f8',flags='C'); F=ctypes.c_double
L.ss_mass.restype=F; L.ss_mass.argtypes=[F,F]; L.ss_spring.argtypes=[F,F,D]; L.ss_middle.argtypes=[F,F,D]; L.ss_run.argtypes=[ctypes.c_int,F,D,D,D,D,D]
HELD=.4  # the skin in the middle of the breast follows its bone by this much: its weight there (0.67) against the spine's (0.99)
def mass(size,weight=0.): return L.ss_mass(size,weight)
def spring(loose,m): o=np.zeros(3); L.ss_spring(loose,m,o); return o
def middle(m,shoulders=30.8): o=np.zeros(3); L.ss_middle(shoulders,m,o); return o
def new(place,ahead,up,dt,size,loose=0.):
    o=np.zeros((len(place),3)); L.ss_run(len(place),dt,spring(loose,mass(size)),*(np.ascontiguousarray(a,'f8') for a in(place,ahead,up)),o); return o
def old(place,dt,size,loose=0.):
    """FMakeHumanJiggleNode as it was until 2027-01-02: damped against the world, cut off at its room."""
    m=min(max(2**(1.2*min(size,1)),.35),2.6); k=(150+(65-150)*loose)/m; c=(5.5+(3.2-5.5)*loose)/m**.5; room=min((4+3.5*loose)*m**.6,11)
    p=place[0].copy(); v=np.zeros(3); out=[]; n=max(1,int(np.ceil(dt*120-1e-9)))
    for g in place:
        for _ in range(n): v=v+((g-p)*k-v*c)*dt/n; p=p+v*dt/n
        d=p-g; l=np.linalg.norm(d)
        if l>room: d=d/l*room; p=g+d; v=v*.5
        out.append(d)
    return np.array(out)
def smooth(t): t=np.clip(t,0,1); return t*t*(3-2*t)
def chest(name,fps):
    """A clip in place, looped: the chest's place against the drift of the hips, and its turn from rest."""
    z=np.load(f'{WORK}/clips/{name}.npz'); N=list(z['names']); h=z['P'][:,N.index('Hips')].astype('f8')*100; i=N.index('Spine2'); c=z['P'][:,i]*100.; R=np.einsum('nij,kj->nik',z['R'][:,i].astype('f8'),z['R0'][i])
    n=len(h); t=np.arange(n); drift=np.stack([np.polyval(np.polyfit(t,h[:,a],1),t) for a in(0,1)],1); c=c.astype('f8'); c[:,:2]-=drift
    return c,R,n
CLIPS={}
def at(name,t):
    if name not in CLIPS: CLIPS[name]=chest(name,30)
    c,R,n=CLIPS[name]; f=(t*30)%(n-1); i=int(f); w=f-i; r=R[i]*(1-w)+R[i+1]*w; u,_,v=np.linalg.svd(r); return c[i]*(1-w)+c[i+1]*w,u@v
def path(parts,fps=60):
    """parts: (seconds, clip, cm/s wanted, degrees a second, leap cm/s or 0). Returns place, ahead, up of the left breast, and each part's frames."""
    dt=1/fps; root=np.zeros(3); yaw=0.; v=0.; vz=0.; T=0.; P=[];A=[];U=[];S=[]; mix={}
    for secs,clip,speed,turn,leap in parts:
        a=len(P); vz=leap
        for k in range(int(round(secs*fps))):
            v+=np.clip(speed-v,-1800*dt,1000*dt); yaw+=np.radians(turn)*dt*smooth(k*dt/.12); T+=dt
            vz-=981*dt; root[2]=max(root[2]+vz*dt,0); vz=vz if root[2]>0 else 0
            root[:2]+=np.array([np.sin(yaw),-np.cos(yaw)])*v*dt
            for q in set(mix)|{clip}: mix[q]=np.clip(mix.get(q,0. if mix else 1.)+(dt if q==clip else -dt)/.2,0,1)
            w=sum(mix.values()); c=0;r=0
            for q,x in mix.items():
                if x>0: cc,rr=at(q,T); c=c+cc*x/w; r=r+rr*x/w
            u,_,vv=np.linalg.svd(r); r=u@vv; Y=np.array([[np.cos(yaw),-np.sin(yaw),0],[np.sin(yaw),np.cos(yaw),0],[0,0,1]])
            r=Y@r; P.append(root+Y@c); A.append(r@[0,-1,0]); U.append(r@[0,0,1])
        S.append((a,len(P)))
    return np.array(P),np.array(A),np.array(U),S
PARTS=[('walk',(3.,'SmokeWalk',140,0,0)),('stop',(1.5,'Stand',0,0,0)),('run',(3.,'PanicRun',420,0,0)),('stop from a run',(1.5,'Stand',0,0,0)),('turn',(.5,'Stand',0,260,0)),('after the turn',(1.2,'Stand',0,0,0)),('jump',(1.4,'Stand',0,0,300))]
def still():  # the walk's first pose, held
    c,R,n=chest('SmokeWalk',30); CLIPS['Stand']=(np.repeat(c.mean(0)[None],3,0),np.repeat(np.eye(3)[None],3,0),3)
def measure(o,ahead,up,a,b):
    side=np.cross(ahead,up); e=np.stack([(o*side).sum(1),(o*ahead).sum(1),(o*up).sum(1)],1)[a:b]; e=e-e.mean(0); return np.sqrt((e**2).sum(1).mean()),np.ptp(e,0)
if __name__=='__main__':
    still(); P,A,U,S=path([p for _,p in PARTS]); dt=1/60
    print('swing on screen, cm: typical (rms) and widest way up and down / sideways')
    for size in(-.5,0,.5,1,1.5,2):
        m=middle(mass(size)); q=P+np.cross(A,U)*m[0]+A*m[1]+U*m[2]; n=new(q,A,U,dt,size); print(f'size {size:+.1f}  mass {mass(size):.2f}  {np.sqrt(spring(0,mass(size))[0])/6.283:.2f} Hz  room {spring(0,mass(size))[2]:.1f}')
        o=old(P,dt,size) if size<=1 else None; R=[]
        for (name,_),(a,b) in zip(PARTS,S):
            r,w=measure(n,A,U,a,b); t=f'   {name:16s} {HELD*r:5.2f}  {HELD*w[2]:5.2f} / {HELD*w[0]:5.2f}'
            if o is not None: r0,w0=measure(o,A,U,a,b); t+=f'   before {HELD*r0:5.2f}  {HELD*w0[2]:5.2f} / {HELD*w0[0]:5.2f}   x{r/r0:.2f}'; R.append(r/r0)
            print(t)
        if R: print(f'   all together x{np.exp(np.mean(np.log(R))):.2f}')
