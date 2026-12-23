"""The real leopard's face markings as coloured points on its (jaw-closed) head, in the same cm as the fit. Private asset: never in Git."""
import sys; sys.argv=['x','-11']
exec(open('leon.py').read().split("if __name__")[0])
from scipy.spatial import cKDTree
big=tl==0; skin=np.where((np.abs(hm)<[.16,.24,.2]).all(1)&big&(hm[:,1]<.18))[0]; P=p[t[skin]]*100; rng=np.random.default_rng(0)
A=np.linalg.norm(np.cross(P[:,1]-P[:,0],P[:,2]-P[:,0]),axis=1); n=500000; k=rng.choice(len(P),n,p=A/A.sum()); b=rng.dirichlet([1,1,1],n)
q=(P[k]*b[...,None]).sum(1); uv=(L['tuv'][skin][k]*b[...,None]).sum(1); im=np.asarray(Image.open('leo_Leopard_Hybrid_A2_Diffuse.png').convert('RGB')); h,w=im.shape[:2]
c=(im[np.clip(((1-uv[:,1]%1)*(h-1)).astype(int),0,h-1),np.clip((uv[:,0]%1*(w-1)).astype(int),0,w-1)]/255.)**2.2
tr=cKDTree(q); sub=rng.choice(n,20000,replace=False); d,j=tr.query(q[sub],k=600); lo=np.median(c[j],1); d,j=cKDTree(q[sub]).query(q,k=3); soft=lo[j].mean(1)
np.savez('leocol.npz',p=q.astype('f4'),c=c.astype('f4'),soft=soft.astype('f4')); print(q.min(0),q.max(0),np.percentile(c,[5,50,95],axis=0))
