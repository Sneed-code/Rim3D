import sys,os; sys.path.insert(0,'/home/user/orc'); os.chdir('/home/user/orc')
import numpy as np,lab as L,ref,extras as X,faces as F,show,show4
n=sys.argv[1]; f=F.Face(n); P=np.load(f'face_{n}.npy'); q,_=L.pose(P,ref.turns(P)); parts=[X.eyes(q,L.base('m')),X.tusks(at=f.p,**show4.TUSK[n])]; z=np.load(f'hair_{n}.npz',allow_pickle=True); d=dict(hair=z['hair'],hairr=z['hairr'],haircol=z['haircol']); parts+=[x.item() for k,x in z.items() if k.startswith('part')]
np.savez('/tmp/bv.npz',p=q[:L.S],faces=L.H.faces,uv=L.H.uv[L.H.uv_faces].reshape(-1,2),parts=len(parts),**{f'part{i}':np.array(v,dtype=object) for i,v in enumerate(parts)},**d)
show.render('bv',show.views('b','bv'),tex=f'/tmp/tex_{n}',samples=16); show.sheet('bv','/tmp/b.png')
