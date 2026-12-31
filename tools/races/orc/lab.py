"""numpy lab: figure, skeleton pose, clay pictures. Axes: metres, z up, front -y, body's left +x."""
import sys,json,os,numpy as np,subprocess
R='/home/user/rim3d/'; sys.path.insert(0,R+'tools/makehuman')
import mh_builds as B, mh_races as MR
from scipy.spatial import cKDTree
O='/home/user/orc/'; D=O+'ext/mpfb2/src/mpfb/data/'
H=B.Human(O+'mh'); S=B.SKIN
rig=json.load(open(D+'rigs/standard/rig.game_engine.json')); par={k:v.get('parent') or '' for k,v in rig.items()}
W0=json.load(open(D+'rigs/standard/weights.game_engine.json'))['weights']; BN=[];
def _add(b):
    if b in BN: return
    if par[b]: _add(par[b])
    BN.append(b)
for _b in rig: _add(_b)
NV=len(H.rest)
W=np.zeros((NV,len(BN)))
for b,rows in W0.items():
    if b in BN and rows:
        a=np.array(rows); W[a[:,0].astype(int),BN.index(b)]+=a[:,1]
W/=np.maximum(W.sum(1,keepdims=True),1e-9)
def asset(kind,name):
    import gzip
    d=np.zeros((NV,3)); a=np.array([l.split() for l in gzip.open(f'{R}assets/{kind}/{name}.target.gz','rt') if l.strip() and l[0]!='#'],float)
    d[a[:,0].astype(int)]=a[:,1:]; return B.metres(d)
def base(s): return B.metres(H.rest+H.macro(**B.BASE[s]))
def muscular(s): return B.metres(H.macro(**{**B.BASE[s],'muscle':1.0})-H.macro(**B.BASE[s]))
def heavy(s): return B.metres(H.macro(**{**B.BASE[s],'weight':1.0})-H.macro(**B.BASE[s]))
def joints(p): return {b:p[v].mean(0) for b,v in H.joint_verts.items()}
def rot(a,b):
    a=a/np.linalg.norm(a);b=b/np.linalg.norm(b);v=np.cross(a,b);c=a@b;K=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]]);return np.eye(3)+K+K@K/(1+c)
def axis(ax,deg):
    ax=np.array(ax,float)/np.linalg.norm(ax);t=np.radians(deg);K=np.array([[0,-ax[2],ax[1]],[ax[2],0,-ax[0]],[-ax[1],ax[0],0]]);return np.eye(3)+np.sin(t)*K+(1-np.cos(t))*K@K
def clay(jobs):
    """jobs: [dict(p=points, out=png, view='front|side|back' or (yaw,pitch), centre=(a,b) metres across/up, scale=px per metre, size=(w,h), sub=1)]"""
    T=f'/tmp/clay{os.getpid()}'; os.makedirs(T,exist_ok=True); J=[]
    for i,j in enumerate(jobs):
        np.save(f'{T}/{i}.npy',j['p']); J.append({**{k:v for k,v in j.items() if k!='p'},'p':f'{T}/{i}.npy'})
    np.save(f'{T}/faces.npy',H.faces); json.dump(J,open(f'{T}/jobs.json','w'))
    r=subprocess.run(['blender','-b','--python',O+'clay.py','--',T],capture_output=True,text=True)
    if 'CLAYDONE' not in r.stdout: print(r.stdout[-2000:],r.stderr[-2000:])
def pose(p,turns):
    """turns {bone: 3x3 world rotation of the bone, relative to rest (absolute)}; children inherit the parent's."""
    J=joints(p); M={}
    for b in BN:
        if par[b]=='' : r=turns.get(b,np.eye(3)); M[b]=(r,J[b]-r@J[b]) if b in J else (r,np.zeros(3)); continue
        pr,pt=M[par[b]]; r=turns.get(b,pr); j=pr@J[b]+pt; M[b]=(r,j-r@J[b])
    A=np.einsum('vb,bij->vij',W,np.array([M[b][0] for b in BN])); t=W@np.array([M[b][1] for b in BN])
    return np.einsum('vij,vj->vi',A,p)+t,A
