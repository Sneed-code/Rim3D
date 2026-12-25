"""The dog's head for the wolf: turned to face -y, scaled to the pawn's eyes, muzzle shortened. Writes wolfskin / wolfcol / wolfteeth."""
import numpy as np
from hum import *
from PIL import Image
from scipy.spatial import cKDTree
import scipy.sparse as sp, scipy.sparse.csgraph as cg
SHORT=.66; PITCH=15
L=np.load('dog.npz'); v=L['v']; t=L['t']; el,er=np.array([-3.124,4.736,2.018]),np.array([-3.22,4.877,2.019]); o=(el+er)/2; S=.031/(np.linalg.norm(el-er)/2)
x=(el-er)/np.linalg.norm(el-er); x[2]=0; x/=np.linalg.norm(x); y=np.array([-x[1],x[0],0]); fw=np.array([-3.40,4.655,0])-o*[1,1,0]; y=y if y@fw<0 else -y; R=np.stack([x,y,[0,0,1]])
p=(v-o)@R.T*S
if np.linalg.det(R)<0: raise SystemExit('mirrored')
q=p*100; a_=np.radians(PITCH)*np.clip((9-q[:,1])/6,0,1); q=np.c_[q[:,0],q[:,1]*np.cos(a_)+q[:,2]*np.sin(a_),q[:,2]*np.cos(a_)-q[:,1]*np.sin(a_)]; q[:,1]=np.where(q[:,1]<0,q[:,1]*SHORT,q[:,1]); p=q/100
key=np.round(v*1e4).astype(np.int64); _,inv=np.unique(key,axis=0,return_inverse=True); tt=inv.ravel()[t]; n=inv.max()+1
A=sp.coo_matrix((np.ones(len(tt)*2),(np.r_[tt[:,0],tt[:,1]],np.r_[tt[:,1],tt[:,2]])),(n,n)); nc,lab=cg.connected_components(A,False); tl=lab[tt[:,0]]; hm=p[t].mean(1)
if __name__=='__main__':
    near=(np.abs(hm)<[.16,.24,.24]).all(1)&(hm[:,1]<.16); skin=(tl==0)&near&(hm[:,1]<.12)
    np.savez('wolfskin.npz',p=p,t=t[skin],eye=np.array([[.031,0,0],[-.031,0,0]]))
    # teeth, gums and tongue with their own colours; how much each point rides the lower jaw
    g=list(L['g']); W=L['w']; lw=W[:,[i for i,n_ in enumerate(g) if ('teeth.B' in n_ or 'tongue' in n_ or 'jaw' in n_)]].sum(1); out={}
    for i,c in enumerate((1,2,3)):
        k=np.unique(t[tl==c]); m=np.full(len(p),-1); m[k]=np.arange(len(k)); out.update({'p%d'%i:p[k]*100,'t%d'%i:m[t[tl==c]],'low%d'%i:lw[k].clip(0,1)}); uv=np.zeros((len(p),2)); uv[t[tl==c].ravel()]=L['tuv'][tl==c].reshape(-1,2); out['uv%d'%i]=uv[k]; print('part',c,'low',lw[k].mean().round(2),'uv',uv[k].min(0).round(2),uv[k].max(0).round(2))
    np.savez('wolfteeth.npz',**out)
    P={'l':(p,t[near&(tl==0)],(.6,.55,.5)),'e':(p,t[(tl>=4)],(.9,.9,.9)),'tth':(p,t[(tl==1)|(tl==2)|(tl==3)],(.8,.3,.3))}
    scene('dgf',P,dict(front=(0,0)),(0,0,-.03),1,res=[1000,1000],ortho=.24,spp=16); scene('dgs',P,dict(side=(90,0)),(0,0,-.03),1,res=[1000,1000],ortho=.24,spp=16)
    print('eyes',[p[t[tl==c]].reshape(-1,3).mean(0).round(4) for c in(4,5)],'nose',p[t[skin]].reshape(-1,3).min(0))
