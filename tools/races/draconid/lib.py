"""common: the pawn's body as the game has it (shared-bodies/Creator*.npz), posed and scaled as on the sheet, clay pictures, outline fit. metres"""
import numpy as np,sys,os,gzip,cv2,scipy.sparse as sp,scipy.sparse.linalg as sl
from scipy.spatial import cKDTree as KT
sys.path[:0]=['/home/user/drac','/home/user/rim3d/tools/makehuman']
import qclay
R='/home/user/rim3d/'; ss=lambda a,b,x:(lambda q:q*q*(3-2*q))(np.clip((np.asarray(x,float)-a)/(b-a),0,1)); unit=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-12)
REF=np.asarray(__import__('PIL.Image').Image.open('/mnt/user-data/uploads/8b45dbbc-image.png'))
MAIN=['pelvis','spine_01','spine_02','spine_03','neck_01','head']+[b+s for s in('_l','_r') for b in('clavicle','upperarm','lowerarm','hand','thigh','calf','foot','ball')]+[f'{f}_0{i}_{s}' for s in 'lr' for f in('thumb','index','middle','ring','pinky') for i in(1,2,3)]
PAR={'pelvis':'','spine_01':'pelvis','spine_02':'spine_01','spine_03':'spine_02','neck_01':'spine_03','head':'neck_01'}
for s in '_l','_r':
    PAR.update({'clavicle'+s:'spine_03','upperarm'+s:'clavicle'+s,'lowerarm'+s:'upperarm'+s,'hand'+s:'lowerarm'+s,'thigh'+s:'pelvis','calf'+s:'thigh'+s,'foot'+s:'calf'+s,'ball'+s:'foot'+s})
    for f in('thumb','index','middle','ring','pinky'): PAR.update({f'{f}_01{s}':'hand'+s,f'{f}_02{s}':f'{f}_01{s}',f'{f}_03{s}':f'{f}_02{s}'})
def main_of(g):
    if g in PAR: return g
    s=g[-2:]
    for a,b in(('lowerarm_twist','lowerarm'),('upperarm_twist','upperarm'),('arm_soft','upperarm'),('thigh_soft','thigh')):
        if g.startswith(a): return b+s
    if g.startswith('breast'): return 'spine_03'
    return 'spine_01' if g=='belly' else 'pelvis'
def faces(D,k='body'):
    s=np.r_[0,np.cumsum(D[k+'_ls'])]; v=D[k+'_lv']; return [tuple(map(int,v[a:b])) for a,b in zip(s[:-1],s[1:])]
def tri(F): return np.array([(f[0],f[i],f[i+1]) for f in F for i in range(1,len(f)-1)])
def vnorm(p,t): return qclay.vn(p,t)
def rot(a,b):
    a=unit(np.asarray(a,float));b=unit(np.asarray(b,float));v=np.cross(a,b);c=a@b;K=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]]);return np.eye(3)+K+K@K/(1+c)
def ax(v,deg):
    v=unit(np.array(v,float));t=np.radians(deg);K=np.array([[0,-v[2],v[1]],[v[2],0,-v[0]],[-v[1],v[0],0]]);return np.eye(3)+np.sin(t)*K+(1-np.cos(t))*K@K
NEXT=dict(upperarm='lowerarm',lowerarm='hand',thigh='calf',calf='foot')
class Body:
    def __init__(s,sex):
        s.sex=sex; s.name='CreatorFemale' if sex=='f' else 'CreatorMale'; D=s.D=np.load(f'/home/user/drac/{s.name}.npz'); s.p=D['body_co'].astype(float); s.F=faces(D); s.T=tri(s.F); s.n=len(s.p); g=list(D['body_g']); s.g=g; W=np.zeros((s.n,len(MAIN))); w=D['body_w']
        for i,q in enumerate(g): W[:,MAIN.index(main_of(q))]+=w[:,i]
        s.W=W/W.sum(1,keepdims=True); s.B={b:p for b,p in zip(D['bones'],D['bh'])}; s.Bt={b:p for b,p in zip(D['bones'],D['bt'])}
        e=np.vstack([s.T[:,[0,1]],s.T[:,[1,2]],s.T[:,[2,0]]]); q=np.vstack([np.array([(f[i],f[(i+1)%len(f)]) for i in range(len(f))]) for f in s.F]); A=sp.coo_matrix((np.ones(len(q)),(q[:,0],q[:,1])),(s.n,)*2).tocsr(); A=((A+A.T)>0).astype(float).tocsr(); s.A=A; dg=np.asarray(A.sum(1)).ravel(); s.Wd=sp.diags(1/np.maximum(dg,1))@A; s.L=sp.identity(s.n)-s.Wd; s.MEM=(sp.diags(dg)-A).tocsr(); s.BIL=(s.L.T@s.L).tocsr()
        s.mir=KT(s.p).query(s.p*[-1,1,1])[1]; s.K=list(D['body_keys'])
    def key(s,k): return s.D['body_d'][s.K.index(k)].astype(float)
    def ix(s,*a): return s.W[:,[i for i,b in enumerate(MAIN) if b.startswith(a)]].sum(1)
    def grp(s,*a): return s.D['body_w'][:,[i for i,b in enumerate(s.g) if b.startswith(a)]].sum(1)
    def smooth(s,x,k=10,a=.5):
        for _ in range(k): x=(1-a)*x+a*(s.Wd@x)
        return x
    def sym(s,D): return (D+D[s.mir]*[-1,1,1])/2
    def build(s,name):
        "one of the body builds (assets/mh_builds), on these points"
        import mh_builds as B
        if not hasattr(s,'H'):
            s.H=B.Human('/home/user/drac/mh'); H=s.H; b=B.metres(H.rest+H.macro(**B.BASE[s.sex]))[:B.SKIN]; V=s.p; k=np.ptp(V[:,2])/np.ptp(b[:,2]); b=b*k; b[:,2]+=V[:,2].min()-b[:,2].min()
            for _ in range(8): d,j=KT(b).query(V); b+=np.median(V-b[j],0)
            d,j=KT(b).query(V,k=4); w=1/(d+1e-3)**2; s.bj,s.bw,s.bk=j,w/w.sum(1,keepdims=True),k; print('build fit mm',np.percentile(d[:,0]*1e3,[50,90,99]).round(1))
        m=np.zeros_like(s.H.rest); r=np.loadtxt(gzip.open(f'{R}assets/mh_builds/{s.sex}_{name}.target.gz')); m[r[:,0].astype(int)]=r[:,1:]; q=B.metres(m)[:B.SKIN]*s.bk; return (q[s.bj]*s.bw[...,None]).sum(1)
    def pose(s,p,turn,size={},move={},long={}):
        """turn {bone: absolute 3x3}, size {bone: times, children too}; gives posed points and each point's 3x3"""
        M={}
        for b in MAIN:
            J=s.B[b]; pa=PAR[b]
            if not pa: r,z,t=turn.get(b,np.eye(3)),1.,J+np.asarray(move.get(b,(0,0,0)))
            else: r0,z0,t0,s0=M[pa]; r=turn.get(b,r0); z=z0*size.get(b,1.); t=t0+z0*r0@s0@(J-s.B[pa])
            e=np.eye(3)
            if b in long: u=unit(s.B[NEXT[b[:-2]]+b[-2:]]-J); e=e+(long[b]-1)*np.outer(u,u)
            M[b]=(r,z,t,e)
        s.M=M; A=np.einsum('vb,bij->vij',s.W,np.array([M[b][0]@M[b][3]*M[b][1] for b in MAIN])); o=s.W@np.array([M[b][2]-M[b][1]*M[b][0]@M[b][3]@s.B[b] for b in MAIN]); return np.einsum('vij,vj->vi',A,p)+o,A
V=dict(front=(np.array([1.,0,0]),np.array([0,0,1.]),np.array([0,-1.,0])),side=(np.array([0,1.,0]),np.array([0,0,1.]),np.array([1.,0,0])),back=(np.array([-1.,0,0]),np.array([0,0,1.]),np.array([0,1.,0])))
# the sheet: box of each view, px a metre, where the body's middle (front, back) or its heel (side) is, the floor
SH=dict(m=dict(S=255.,front=((120,0,460,520),288.5),side=((540,0,990,520),668.),back=((1020,0,1375,520),1198.),floor=dict(front=513,side=515,back=514)),
        f=dict(S=289.,front=((165,520,425,1020),293.5),side=((550,520,975,1020),662.),back=((1075,520,1330,1020),1201.),floor=dict(front=1012,side=1011,back=1012)))
def refmask(sex,v):
    (a,b,c,d),_=SH[sex][v]; m=(REF[...,3]>225).astype('u1'); q=REF[...,:3].astype(int); sat=(q.max(2)>235)&(np.sort(q,2)[...,1]<40); m[sat]=0; z=np.zeros_like(m); z[b:d,a:c]=m[b:d,a:c]; z=cv2.morphologyEx(z,cv2.MORPH_OPEN,np.ones((3,3),'u1')); n,l,st,_=cv2.connectedComponentsWithStats(z); z=(l==1+st[1:,4].argmax()).astype('u1'); n,l,st,_=cv2.connectedComponentsWithStats(1-z)
    for i in range(1,n):
        if st[i,4]<60: z[l==i]=1
    return z
class View:
    def __init__(s,sex,v,y0=0.,z0=0.): s.sex,s.v=sex,v; s.box,s.c=SH[sex][v]; s.S=SH[sex]['S']; s.fl=SH[sex]['floor'][v]; s.y0,s.z0=y0,z0; s.r,s.u,s.d=V[v]
    def px(s,p): return np.c_[s.c+((p@s.r)-(s.y0 if s.v=='side' else 0))*s.S,s.fl-(p[:,2]-s.z0)*s.S]
def contour(mask):
    b=cv2.GaussianBlur(mask.astype('f4'),(0,0),1.5); gx=cv2.Sobel(b,cv2.CV_32F,1,0); gy=cv2.Sobel(b,cv2.CV_32F,0,1); P,N=[],[]
    for c in cv2.findContours(mask,cv2.RETR_LIST,cv2.CHAIN_APPROX_NONE)[0]:
        c=c[::2,0]
        if len(c)<12: continue
        n=-np.c_[gx[c[:,1],c[:,0]],gy[c[:,1],c[:,0]]]; l=np.linalg.norm(n,axis=1); ok=l>1e-3; P.append(c[ok]); N.append(n[ok]/l[ok,None])
    return np.concatenate(P).astype(float),np.concatenate(N)
def mmask(px,F,shape=(1024,1536)):
    m=np.zeros(shape,'u1'); q=np.round(px*16).astype(np.int32)
    for f in F: cv2.fillConvexPoly(m,q[list(f)],1,shift=4)
    return m
def overlay(Bd,q,views,out,F=None,extra=None,col=None):
    "the model's clay picture beside the sheet, and both outlines on each other"
    from PIL import Image
    T=[]
    for w in views:
        a,b,c,d=w.box; W_=max(c-a,d-b); at=np.array([0,0,0.])+w.r*((a+c)/2-w.c)/w.S+(w.r*w.y0 if w.v=='side' else 0)+w.u*(w.z0+(w.fl-(b+d)/2)/w.S); yaw={'front':0,'side':90,'back':180}[w.v]
        pp,tt=(q,Bd.T) if extra is None else extra; im=qclay.shot(pp,tt,at,yaw,0,W_/w.S,W_*2,ao=6,col=col); h,ww=im.shape[:2]; x0=(W_-(c-a)); y0=(W_-(d-b)); im=im[y0:y0+2*(d-b),x0:x0+2*(c-a)].copy()
        r=cv2.resize(np.where(REF[b:d,a:c,3:]>128,REF[b:d,a:c,:3],110).astype('u1'),None,fx=2,fy=2,interpolation=cv2.INTER_CUBIC); rm=refmask(w.sex,w.v)[b:d,a:c]; rm=cv2.resize(rm,None,fx=2,fy=2)
        o=im.copy(); cs=cv2.findContours(rm,cv2.RETR_LIST,cv2.CHAIN_APPROX_NONE)[0]; cv2.drawContours(o,cs,-1,(255,60,60),1); T+=[r,o]
    h=max(t.shape[0] for t in T); W=np.zeros((h,sum(t.shape[1] for t in T),3),'u1'); x=0
    for t in T: W[:t.shape[0],x:x+t.shape[1]]=t; x+=t.shape[1]
    Image.fromarray(W).save(out,quality=88)
