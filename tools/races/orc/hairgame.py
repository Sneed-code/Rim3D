"""The orcs' hair as the game's hair step takes it (tools/makehuman/mh_hair_import.py "own styles"): assets/hair_own/<Style>.strands.xz, laid back from the fitted
head onto MakeHuman's plain one, thinned and evenly spaced, and that head beside it. Run after hair.py and hairf.py: python3 hairgame.py (SEX by itself)"""
import io,json,lzma,os,struct,sys,numpy as np
SEX=os.environ.get('SEX')
if not SEX:
    for s in 'mf': os.system(f'SEX={s} python3 {__file__}')
    sys.exit()
import lab as L,ref
from scipy.spatial import cKDTree
S=L.S; B=L.base(SEX)[:S]; OUT=L.R+'assets/hair_own/'; os.makedirs(OUT,exist_ok=True); UNIT=.00015
#        style        head  metres apart, strands kept of each group (short ones, long ones)
WANT=dict(m=dict(OrcTopknot=('m0',.005,1.,.62),OrcCrest=('m2',.004,1.,1.)),f=dict(OrcBraids=('f0',.0045,.6,.62),OrcTousled=('f1',.004,.85,1.),OrcCrown=('f2',.0045,.8,.6),OrcCurls=('f3',.003,.9,.72),OrcSweep=('f4',.0045,.9,.75)))[SEX]
def even(P,step):
    l=np.linalg.norm(np.diff(P,axis=1),axis=2); a=np.c_[np.zeros(len(P)),np.cumsum(l,1)]; o=[]
    for p,q in zip(P,a):
        n=int(np.clip(np.ceil(q[-1]/step),2,220)); t=np.linspace(0,q[-1],n+1); o.append(np.stack([np.interp(t,q,p[:,i]) for i in range(3)],1))
    return o
for name,(n,step,short,long_) in WANT.items():
    f=np.load(f'face_{n}.npy'); q,_=L.pose(f,ref.turns(f)); q=q[:S]; d=B-q; tr=cKDTree(q); rng=np.random.default_rng(3); z=np.load(f'hair_{n}.npz',allow_pickle=True); out=[]
    for k in z.files:
        if not(k.startswith('hair') and z[k].ndim==3): continue
        H=z[k].astype(float); keep=rng.random(len(H))<(long_ if H.shape[1]>40 else short); H=H[keep]; p=H.reshape(-1,3)
        g,i=tr.query(p,k=48); w=np.exp(-(g/(.012+g[:,:1]))**2*2); w/=w.sum(1,keepdims=True); out+=even((p+(w[...,None]*d[i]).sum(1)).reshape(H.shape),step)      # the skin round it says how far the head is from the plain one
    r=np.array([p[0] for p in out]); far=tr.n and cKDTree(B).query(r)[0]; m=np.array([len(p) for p in out],'<u2'); at=np.round(np.concatenate(out)/UNIT).astype('i4'); st=np.r_[0,np.cumsum(m)[:-1]]; dd=np.diff(at,axis=0,prepend=0); dd[st]=0; e=np.diff(dd,axis=0,prepend=0); e[st]=0; e[np.minimum(st+1,len(e)-1)]=dd[np.minimum(st+1,len(e)-1)]; assert abs(e).max()<32000
    raw=struct.pack('<4siif',b'RHQ1',len(m),len(at),UNIT)+m.tobytes()+at[st].astype('<i4').tobytes()+e.astype('<i2').T.tobytes()
    with open(OUT+name+'.strands.xz','wb') as fh: fh.write(lzma.compress(raw,preset=6))
    print(name,len(m),'strands',len(at),'points, roots off the skin mm',np.percentile(far*1000,[50,99]).round(1),os.path.getsize(OUT+name+'.strands.xz')//1024,'KB',flush=True)
j=L.H.joint_verts['head']; faces=[]; hd=B[:,2]>L.base(SEX)[j].mean(0)[2]-.12; tri=np.concatenate([L.H.faces[:,[0,1,2]],L.H.faces[:,[0,2,3]]]); tri=tri[hd[tri].all(1)]; u,t=np.unique(tri,return_inverse=True)
with lzma.open(OUT+f'head_{SEX}.json.xz','wt') as fh: json.dump(dict(metres=True,positions=B[u].round(5).ravel().tolist(),triangles=t.ravel().tolist(),bones=['head'],bonePositions=L.base(SEX)[j].mean(0).round(5).tolist()),fh)
