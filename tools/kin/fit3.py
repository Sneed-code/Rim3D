from fit2 import *
def pull(V,T,X,near,ec,E,A_marks,its=9,log=print):
    L=np.load(SRC+'skin.npz'); lp=L['p']*100; lt=L['t']; S,SN=surf_samples(lp,lt,5)
    ok=(np.load('vis'+SRC+'.npy')>.35)&(S[:,1]<6)&~((S[:,2]>2.5)&(np.abs(S[:,0])>4.6))&(S[:,2]>-10.5)&~((np.abs(S[:,0])>1.6)&(np.abs(S[:,0])<5.0)&(np.abs(S[:,2])<1.0))
    S,SN=S[ok],SN[ok]; tree=cKDTree(S)
    idx=np.where(near)[0]; inv=-np.ones(len(V),int); inv[idx]=np.arange(len(idx)); t=inv[T[(inv[T]>=0).all(1)]]
    Lp,_=lap(len(idx),t); X0=X[idx].copy(); H=V[idx]; N0=vnorm(H,t); 
    # who is pulled: the face's outside
    er=np.minimum(np.linalg.norm((H-ec)*[1,.6,1.2],axis=1),np.linalg.norm((H*[-1,1,1]-ec)*[1,.6,1.2],axis=1))
    w=ss(1.5,2.0,er)*ss(5.0,2.0,H[:,1])*ss(3.4,1.2,H[:,2])*ss(-10.6,-9.6,H[:,2])
    # not the inside of the mouth and nose: a skin point looks out from the head's middle or lies on its hull
    axis=np.array([0,3.0,-3.0]); out=((H-axis)*N0).sum(1)/np.linalg.norm(H-axis,axis=1); 
    inside=(out<.05); 
    inside=np.load('vis_%d.npy'%len(V))[idx]<.07; w=np.where(inside,0,w)
    keep=np.zeros(len(idx)); keep[er<1.35]=1; keep[(H[:,1]>5.5)|(H[:,2]>6)|(H[:,2]<-12)]=1
    mk=inv[A_marks]; Y=X0.copy()
    for k in range(its):
        al=[60,40,25,15,9,6,4,3,2.2][min(k,8)]; N=vnorm(Y,t)
        d,j=tree.query(Y,k=12); q=S[j]; n=SN[j]; good=(n*N[:,None]).sum(2)>.45; d=np.where(good,d,99); b=d.argmin(1); r=np.arange(len(Y)); d=d[r,b]; q=q[r,b]; n=n[r,b]
        ww=w*(d<3.2); 
        # mostly towards the plane, a little towards the point
        tgt=Y+((q-Y)*n).sum(1)[:,None]*n*.85+(q-Y)*.15
        W=sp.diags(ww); K=sp.diags(keep*50); M=np.zeros(len(Y)); M[mk]=3*(.75**k)
        A=(al*(Lp.T@Lp)+W+K+sp.diags(M)+1e-4*sp.eye(len(Y))).tocsc(); s=sl.splu(A)
        U=(Y-X0)
        rhs=W@(tgt-X0)+0*U
        u=s.solve(rhs); Y=X0+u; 
        log(k,'off the animal %.2f mm (median)  %.2f (90%%)'%(np.median(d[ww>.5])*10,np.percentile(d[ww>.5],90)*10))
    X=X.copy(); X[idx]=Y; return X,idx,t,inside
def eyecol(D):
    "a cat's eye: slit-ish pupil, amber iris, dark rim"
    e=D['eyes_co']*100.; out=np.zeros((len(e),3))
    for sg in(1,-1):
        k=e[:,0]*sg>0; q=e[k]; mid=(q.min(0)+q.max(0))/2; r=np.hypot(q[:,0]-mid[0],q[:,2]-mid[2]); fr=q[:,1]<mid[1]
        c=np.full((k.sum(),3),(.62,.58,.5)); ir=fr&(r<.66); c[ir]=(.55,.36,.05); c[fr&(r<.72)&(r>=.56)]=(.05,.035,.01); c[fr&(np.hypot((q[:,0]-mid[0])*1.5,q[:,2]-mid[2])<.26)]=.003
        out[k]=c
    return out
def show(name,D,F,near,X,ye,views=None,col=None,**kw):
    FF=[q for q in F if near[q].all()]
    P=dict(body=(X/100,FF,(.42,.40,.38)),eyes=(ye/100,faces(D,'eyes'),(.8,.8,.8)))
    scene(name,P,views or dict(front=(0,0),q=(35,5),side=(90,0),low=(25,-35)),(0,.02,-.03),.75,**{**dict(res=[700,700]),**kw})
    Z=dict(np.load(name+'_s.npz',allow_pickle=True)); Z['eyes_c']=eyecol(D)
    if col is not None: Z['body_c']=col
    np.savez(name+'_s.npz',**Z)
def eyes_of(D,c,E):
    eye=(D['eyes_co']-c)*100; s=np.sign(eye[:,:1]); o=s*0+1; return E(eye*np.c_[s,o,o])*np.c_[s,o,o]
def full(sex,**kw):
    D,c,F,T,V,X,near,m,f,E,ec=fit(sex,**kw); mi=marks(sex,D,V); mi=np.unique(np.r_[mi,m[mi]])
    X,idx,t,ins=pull(V,T,X,near,ec,E,mi,log=lambda *a:None); X=(X+X[m]*[-1,1,1])/2
    return D,c,F,T,V,X,near,m,E,ec,ins,idx
if __name__=='__main__':
    sex=sys.argv[1]; D,c,F,T,V,X,near,m,E,ec,ins,idx=full(sex); ye=eyes_of(D,c,E)
    show('f3',D,F,near,X,ye)
