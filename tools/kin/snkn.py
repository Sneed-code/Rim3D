"""The python's head for the Serpentrix ("Test snake head" by jbrown07, CC BY 4.0): turned to face -y, its whole left half kept and mirrored (the right
has a torn lip), scaled to the pawn's eyes. Writes snkskin.npz (metres from the middle between the eyes), and snkfine.npz, the same finer, for
its own scales. python3 snkn.py <the head as npz: p, t>"""
import sys,numpy as np,fast_simplification as fs, scipy.sparse as sp, scipy.sparse.csgraph as cg
from scipy.spatial import cKDTree
SC=.40; MID=np.array([3.4,-24.5,8.])      # cm a unit of the scan's; the middle between its eyes
def clean(p,t):
    e=np.vstack([t[:,[0,1]],t[:,[1,2]]]); n,l=cg.connected_components(sp.coo_matrix((np.ones(len(e)),(e[:,0],e[:,1])),(len(p),)*2),False); b=np.bincount(l); print('pieces',np.sort(b)[::-1][:6]); k=(l==b.argmax())[t[:,0]]; u,i=np.unique(t[k],return_inverse=True); return p[u],i.reshape(-1,3)
def outer(p,t,res=1500):
    "only what is seen from outside: it is a CT picture, with skull, teeth and vessels in it"
    from embreex import rtcore_scene as rs; from embreex.mesh_construction import TriangleMesh
    c=(p.min(0)+p.max(0))/2; r=np.ptp(p,0).max()*.52; S=rs.EmbreeScene(); TriangleMesh(S,((p-c)/r)[t].astype('f4')); see=np.zeros(len(t),bool); n=48; g=(np.arange(res)+.5)/res*2-1; X,Y=np.meshgrid(g,g); X=X.ravel(); Y=Y.ravel()
    for i in range(n):
        z=1-2*(i+.5)/n; a=i*2.399963; d=np.array([np.sqrt(1-z*z)*np.cos(a),np.sqrt(1-z*z)*np.sin(a),z])
        if d[1]>.75: continue
        u=np.cross(d,[0,0,1.]); u/=np.linalg.norm(u); v=np.cross(d,u); o=(X[:,None]*u+Y[:,None]*v+d*4).astype('f4'); k=S.run(o,np.tile(-d,(len(o),1)).astype('f4')); see[k[k>=0]]=True
    m=np.zeros(len(p),bool); m[t[see]]=True; return t[m[t].sum(1)>1]
if __name__=='__main__':
    Z=np.load(sys.argv[1]); p=Z['p'].astype(float); t=Z['t']; q=np.c_[p[:,0],-p[:,2],p[:,1]]; _,u,i=np.unique(q.round(4),axis=0,return_index=True,return_inverse=True); q=q[u]; t=i.ravel()[t]; t=t[(t[:,0]!=t[:,1])&(t[:,1]!=t[:,2])&(t[:,0]!=t[:,2])]
    k=(q[:,1]<18)[t].all(1); u,i=np.unique(t[k],return_inverse=True); q=q[u]; t=i.reshape(-1,3); t=outer(q,t); u,i=np.unique(t,return_inverse=True); q=q[u]; t=i.reshape(-1,3); q,t=clean(q,t); print(len(t))
    # its left half and that half's mirror picture
    q=(q-MID)*SC; q[:,2]*=1; n=len(q); k=(q[:,0]<.02)[t].all(1)&(q[:,1]<14)[t].all(1); t=t[k]; u,i=np.unique(t,return_inverse=True); q=q[u]; t=i.reshape(-1,3); q,t=clean(q,t); n=len(q); q[:,0]=np.minimum(q[:,0],0); q=np.vstack([q,q*[-1,1,1]]); t=np.vstack([t,t[:,::-1]+n]); np.savez('snkfine.npz',p=(q/100).astype('f4'),t=t.astype('i4'))
    q,t=fs.simplify(q.astype('f4'),t.astype('i4'),target_count=120000); np.savez('snkskin.npz',p=q/100,t=t,eye=np.array([[.031,0,0],[-.031,0,0]])); print(len(t))
