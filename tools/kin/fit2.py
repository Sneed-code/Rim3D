from kinfit import *; import sys
def load(sex):
    D=np.load(sex+'.npz'); e=D['eyes_co'].astype(float); c=np.array([0,(e[:,1].min()+e[:,1].max())/2,e[:,2].mean()])
    F=faces(D,'body'); return D,c,F,(D['body_co']-c)*100.
def vuv(D):
    uv=np.zeros((len(D['body_co']),2)); uv[D['body_lv']]=D['body_uv']; return uv
def marks(sex,D,V):
    Df,cf,Ff,Vf=(D,None,None,V) if sex=='CreatorFemale' else load('CreatorFemale')
    i=cKDTree(Vf).query([m[0] for m in MARK])[1]
    if sex!='CreatorFemale':
        hd=np.where(V[:,2]>-13)[0]; r,j=cKDTree(vuv(D)[hd]).query(vuv(Df)[i]); print('uv match',r.max()); i=hd[j]
    return i
def mirror(V):
    r,m=cKDTree(V).query(V*[-1,1,1]); return m,r
def fit(sex,log=print,tilt=11,esc=1.16,emv=(.50,-.10,.0)):
    D,c,F,V=load(sex); T=tri(F); mi=marks(sex,D,V); m,r=mirror(V); 
    src=V[mi]; dst=np.array([q[1] for q in MARK],float); off=src[:,0]>.2
    src[~off,0]=0
    # eyes: a turn, a widening and a small move, exact for lids and eyeball alike
    ec=(D['eyes_co']-c)*100; ec=ec[ec[:,0]>0]; ec=(ec.min(0)+ec.max(0))/2
    ering=[]; 
    for a in np.linspace(0,2*np.pi,12,endpoint=False):
        for rr,dy in((1.0,-.9),(1.7,-.5)): ering.append(ec+[rr*np.cos(a),dy,.8*rr*np.sin(a)])
    ering=np.vstack([ering,[ec],[ec+[0,1,0]]])
    th=np.radians(tilt); R=np.array([[np.cos(th),0,np.sin(th)],[0,1,0],[-np.sin(th),0,np.cos(th)]])
    def E(x): return (x-ec)@R.T*esc+ec+np.array(emv)
    A=np.r_[src,src[off]*[-1,1,1],ering,ering*[-1,1,1]]; B=np.r_[dst,dst[off]*[-1,1,1],E(ering),E(ering)*[-1,1,1]]
    # the skull, ears and neck keep still
    fix=V[(V[:,1]>5)&(V[:,2]>-4)&(np.abs(V[:,0])<6.9)|(V[:,2]>8)|((V[:,2]<-13)&(V[:,2]>-22)&(np.abs(V[:,0])<7))][::9]
    A=np.r_[A,fix]; B=np.r_[B,fix]
    f=tps(A,B,1e-3); near=(V[:,2]>-22)&(np.abs(V[:,0])<12); X=V.copy(); X[near]=f(V[near])
    return D,c,F,T,V,X,near,m,f,E,ec
if __name__=='__main__':
    sex=sys.argv[1]; D,c,F,T,V,X,near,m,f,E,ec=fit(sex); print('mirror ok',np.abs(V[m]*[-1,1,1]-V).max(1)[near].max())
    L=np.load('leoskin.npz'); eye=(D['eyes_co']-c)*100; s=np.sign(eye[:,:1]); ye=E(eye*np.c_[s,s*0+1,s*0+1])*np.c_[s,s*0+1,s*0+1]
    C=(.55,.5,.47); FF=[q for q in F if near[q].all()]
    P=dict(body=(X/100,FF,C),eyes=(ye/100,faces(D,'eyes'),(.8,.8,.8)))
    scene('f2',P,dict(front=(0,0),q=(35,5),side=(90,0),low=(25,-35)),(0,.02,-.03),.75,res=[700,700]); np.savez('f2_'+sex+'.npz',X=X)
