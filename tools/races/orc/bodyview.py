import sys,os; sys.path.insert(0,'/home/user/orc'); os.chdir('/home/user/orc')
import numpy as np,lab as L,ref,extras as X,faces as F,show,show4
n=sys.argv[1]; f=F.Face(n); P=np.load(f'face_{n}.npy'); q,_=L.pose(P,ref.turns(P)); W=ref.SEX=='f'; parts=[X.eyes(q,L.base(ref.SEX))]+([] if W else [X.tusks(at=f.p,**show4.TUSK[n])]); z=np.load(f'hair_{n}.npz',allow_pickle=True); d={k:z[k] for k in z.files if k.startswith('hair')}; parts+=[x.item() for k,x in z.items() if k.startswith('part')]

if W:   # the band presses flat what is under it
    import body as Y; z=q[:L.S,2]; u=np.clip((z-.20)/.02,0,1)*np.clip((.42-z)/.02,0,1)*(Y.arm<.2)*(q[:L.S,1]<-.05); q=q.copy(); q[:L.S]+=(L.H.smooth(q[:L.S],10)-q[:L.S])*u[:,None]
np.savez('/tmp/bv.npz',p=q[:L.S],faces=L.H.faces,uv=L.H.uv[L.H.uv_faces].reshape(-1,2),parts=len(parts),**{f'part{i}':np.array(v,dtype=object) for i,v in enumerate(parts)},**d)
show.render('bv',show.views('b','bv'),tex=f'/tmp/tex_{n}',samples=10); show.sheet('bv','/tmp/b.png')
