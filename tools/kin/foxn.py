"""The fox's head for the fox-kin: scaled to the pawn's eyes, mouth closed, muzzle a little shorter. Writes foxskin / foxcol / foxteeth."""
import numpy as np
from hum import *
from PIL import Image
import scipy.sparse as sp, scipy.sparse.csgraph as cg
SHORT=.78; PITCH=13; CLOSE=2.5; BIG=1.17; DEEPER=1.10
L=np.load('fox.npz'); v=L['v']; t=L['t']; W=L['w']; g=[n.rsplit('_',1)[0] for n in L['g']]; mat=L['mat']; uv=L['uv']
o=np.array([-.0088,-.57,.5885]); q=(v-o)*3.1/.0417*BIG
hj=(np.array([-.0075,-.4826,.5471])-o)*3.1/.0417*BIG; lw=W[:,[i for i,n in enumerate(g) if n.startswith(('Jaw','Tongue'))]].sum(1); a=np.radians(CLOSE); r=q-hj
rr=np.c_[r[:,0],r[:,1]*np.cos(a)+r[:,2]*np.sin(a),r[:,2]*np.cos(a)-r[:,1]*np.sin(a)]; q=hj+r*(1-lw[:,None])+rr*lw[:,None]
a_=np.radians(PITCH)*np.clip((9-q[:,1])/6,0,1); q=np.c_[q[:,0],q[:,1]*np.cos(a_)+q[:,2]*np.sin(a_),q[:,2]*np.cos(a_)-q[:,1]*np.sin(a_)]; q[:,1]=np.where(q[:,1]<0,q[:,1]*SHORT,q[:,1]); q[:,2]=np.where(q[:,2]<0,q[:,2]*DEEPER,q[:,2]); p=q/100
key=np.round(v*2e4).astype(np.int64); _,inv=np.unique(key,axis=0,return_inverse=True); tt=inv.ravel()[t]; n=inv.max()+1
A=sp.coo_matrix((np.ones(len(tt)*2),(np.r_[tt[:,0],tt[:,1]],np.r_[tt[:,1],tt[:,2]])),(n,n)); nc,lab=cg.connected_components(A,False); tl=lab[tt[:,0]]; hm=p[t].mean(1)
near=(np.abs(hm)<[.16,.24,.24]).all(1)&(hm[:,1]<.12)
if __name__=='__main__':
    for c in range(nc):
        k=np.unique(t[tl==c]); 
        if near[tl==c].any(): print(c,(tl==c).sum(),mat[t[tl==c][0]] if 0 else '',(p[k].min(0)*100).round(1),(p[k].max(0)*100).round(1),'jaw',lw[k].mean().round(2),'uv',uv[k].mean(0).round(2))
    im=np.asarray(Image.open('foxraw/img0.png').convert('RGB')); h,w=im.shape[:2]; C=(im[np.clip((uv[:,1]*(h-1)).astype(int),0,h-1),np.clip((uv[:,0]*(w-1)).astype(int),0,w-1)]/255.)**2.2
    big=np.argmax(np.bincount(tl)); sk=near&(tl==big)
    def pic(nm,vw): scene(nm,{'l':(p,t[sk],(.5,.5,.5))},vw,(0,0,-.03),1,res=[1000,1000],ortho=.24,spp=16); Z=dict(np.load(nm+'_s.npz',allow_pickle=True)); Z['l_c']=C; np.savez(nm+'_s.npz',**Z)
    pic('fxf',dict(front=(0,0),side=(90,0)))
    big_=near&(tl==big)&(hm[:,1]<.12); np.savez('foxskin.npz',p=p,t=t[big_],eye=np.array([[.031,0,0],[-.031,0,0]]))
    # teeth and tongue (its gums are part of the skin)
    out={}; teeth=lambda low:[c for c in range(nc) if (tl==c).sum()>50 and c!=big and hm[tl==c][:,2].mean()<-.02 and (lw[t[tl==c]].mean()>.5)==low and (tl==c).sum()!=360]
    for i,cs in enumerate((teeth(False),teeth(True),[c for c in range(nc) if (tl==c).sum()==360])):
        m=np.isin(tl,cs); k=np.unique(t[m]); mm=np.full(len(p),-1); mm[k]=np.arange(len(k)); out.update({'p%d'%i:p[k]*100,'t%d'%i:mm[t[m]],'low%d'%i:np.full(len(k),float(i>0)),'c%d'%i:C[k]}); print('part',i,len(k))
    np.savez('foxteeth.npz',**out)
