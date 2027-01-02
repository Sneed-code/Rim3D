"""a small ray picture maker on embree: sun with soft shadow, sky, skin gloss. pictures of our own models, quickly"""
import numpy as np
from embreex import rtcore_scene as rs; from embreex.mesh_construction import TriangleMesh
import qclay
def render(P,T,col,rough,at,yaw,pitch,width,wh,ao=24,sun=8,L0=(-.55,-.75,.85),bg=(.19,.19,.20),ground=None,seed=0,ss=2,N=None):
    "P metres; wh (w,h) pixels; width metres across"
    W,Hh=wh[0]*ss,wh[1]*ss; y,q=np.radians([yaw,pitch]); d=np.array([np.sin(y)*np.cos(q),-np.cos(y)*np.cos(q),np.sin(q)]); r=np.array([np.cos(y),np.sin(y),0]); u=np.cross(d,r); S=rs.EmbreeScene(); at=np.asarray(at,float); k=10./width; pp=(P-at)*k; TriangleMesh(S,pp[T].astype('f4')); nT=len(T)
    if ground is not None:
        g=(ground-at[2])*k; q_=np.array([[-400,-400,g],[400,-400,g],[400,400,g],[-400,400,g]]); TriangleMesh(S,q_[[[0,1,2],[0,2,3]]].astype('f4'))
    gx=((np.arange(W)+.5)/W-.5)*10; gy=(.5-(np.arange(Hh)+.5)/Hh)*10*Hh/W; X,Y=np.meshgrid(gx,gy); o=(X[...,None]*r+Y[...,None]*u+d*60).reshape(-1,3).astype('f4'); D=np.tile(-d,(len(o),1)).astype('f4'); h=S.run(o,D,output=1); pr=h['primID']; ge=h['geomID']; hit=pr>=0; body=hit&(ge==0); im=np.tile(np.array(bg,float),(len(o),1)); rng=np.random.default_rng(seed); N=qclay.vn(P,T) if N is None else N
    ix=np.where(hit)[0]; x=o[ix]+D[ix]*h['tfar'][ix][:,None]; n=np.tile([0,0,1.],(len(ix),1)); c=np.tile(np.array(bg)*1.05,(len(ix),1)); ro=np.full(len(ix),.95); b=body[ix]; t=pr[ix][b]; uu,vv=h['u'][ix][b],h['v'][ix][b]; w=np.c_[1-uu-vv,uu,vv]; tt=T[t]; nn=(N[tt]*w[...,None]).sum(1); nn/=np.maximum(np.linalg.norm(nn,axis=1),1e-9)[:,None]; fl=np.sign(nn@d); nn*=np.where(fl==0,1,fl)[:,None]; n[b]=nn; c[b]=(col[tt]*w[...,None]).sum(1); ro[b]=(rough[tt]*w).sum(1)
    xo=(x+n*.006).astype('f4'); L=np.array(L0,float); L=L[0]*r*-1*-1+L[1]*(-d)*-1*-1*0+np.array([0,0,L[2]])+d*.55 if 0 else (r*L0[0]+d*-L0[1]*.9+np.array([0,0,1.])*L0[2]); L/=np.linalg.norm(L); sh=np.zeros(len(x))
    for _ in range(sun): l=L+rng.normal(size=(len(x),3))*.05; l/=np.linalg.norm(l,axis=1)[:,None]; sh+=S.run(xo,l.astype('f4'))<0
    sh/=sun; A=np.zeros(len(x)); sky=np.zeros(len(x))
    for _ in range(ao): v=rng.normal(size=(len(x),3)); v/=np.linalg.norm(v,axis=1)[:,None]; v=n+v*.99; v/=np.linalg.norm(v,axis=1)[:,None]; f=S.run(xo,v.astype('f4'))<0; A+=f; sky+=f*(.55+.45*v[:,2])
    A/=ao; sky/=ao; nl=np.clip(n@L,0,1); hv=L+d; hv/=np.linalg.norm(hv); a2=np.clip(ro,.05,1)**4; nh=np.clip(n@hv,0,1); ggx=a2/(np.pi*(nh*nh*(a2-1)+1)**2); nv=np.clip(n@d,.02,1); fr=.04+.96*(1-nv)**5
    rf=2*(n@d)[:,None]*n-d; rs_=(.5+.5*rf[:,2])*fr*(1-ro)*.9*A; rim=np.clip(n@(-r*L0[0]*1.2+np.array([0,0,.35])-d*.1),0,1)*.35*A; out=c*(2.3*nl*sh+.85*sky+rim)[:,None]+(.04*ggx*nl*sh*.55+rs_*.55)[:,None]*np.array([1,.98,.95]); im[ix]=out
    im=im.reshape(Hh,W,3); im=im.reshape(wh[1],ss,wh[0],ss,3).mean((1,3)); im=im*1.0; im=np.where(im<.6,im,.6+.4*(1-np.exp(-(im-.6)/.4))); return (np.clip(im,0,1)**(1/2.2)*255).astype('u1')
def refine(P,N,T,W=None,levels=3,lim=None):
    "every triangle cut in four, points laid on the curved surface between; gives points, normals, triangles, and where each came from (triangle, share)"
    nT=len(T); m=2**levels; g=[(i/m,j/m) for i in range(m+1) for j in range(m+1-i)]; idx={q:k for k,q in enumerate([(i,j) for i in range(m+1) for j in range(m+1-i)])}; b=np.array([(1-u-v,u,v) for u,v in g]); f=[]
    for i in range(m):
        for j in range(m-i):
            f.append((idx[i,j],idx[i+1,j],idx[i,j+1]))
            if i+j<m-1: f.append((idx[i+1,j],idx[i+1,j+1],idx[i,j+1]))
    f=np.array(f); K=len(b); A,B_,C=[P[T[:,i]] for i in range(3)]; na,nb,nc=[N[T[:,i]] for i in range(3)]; q=np.einsum('kj,tji->tki',b,np.stack([A,B_,C],1)); pr=lambda X,a,n:X-(((X-a[:,None])*n[:,None]).sum(2))[...,None]*n[:,None]; q_=b[None,:,:1]*pr(q,A,na)+b[None,:,1:2]*pr(q,B_,nb)+b[None,:,2:]*pr(q,C,nc); X=q*.35+q_*.65; n=np.einsum('kj,tji->tki',b,np.stack([na,nb,nc],1)); n/=np.maximum(np.linalg.norm(n,axis=2),1e-9)[...,None]
    X=X.reshape(-1,3); n=n.reshape(-1,3); tr=(f[None]+np.arange(nT)[:,None,None]*K).reshape(-1,3); t=np.repeat(np.arange(nT),K); bb=np.tile(b,(nT,1)); key=np.round(X*1e4).astype(np.int64); _,u,inv=np.unique(key,axis=0,return_index=True,return_inverse=True); inv=inv.ravel(); tr=inv[tr]; tr=tr[(tr[:,0]!=tr[:,1])&(tr[:,1]!=tr[:,2])&(tr[:,0]!=tr[:,2])]; return X[u],n[u],tr,t[u],bb[u]
