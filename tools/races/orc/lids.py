"""Eyes set right on a finished head (tools/makehuman/mh_eyes.py seated): lids round the ball, iris in the middle. The last step on every head before express.py.
Starts from v4/face_<n>.npy, the heads before it. SEX=f python3 lids.py f0 .."""
import sys,numpy as np,lab as L,ref,mh_eyes as E
if __name__=='__main__':
    tri=E.triangles(L.H)
    for n in sys.argv[1:]:
        P=np.load(f'v4/face_{n}.npy'); B=L.base(ref.SEX); q=P.copy()
        for s in(1,-1): q[E.BALL[s]]=B[E.BALL[s]]+P[E.RIM[s]].mean(0)-B[E.RIM[s]].mean(0)
        q=E.seated(L.H,q); np.save(f'face_{n}.npy',q); print(n,[{k:round(v*1000,1) for k,v in E.measure(q,tri,s).items()} for s in(1,-1)],'skin moved mm',(np.linalg.norm(q-P,axis=1)[:L.S].max()*1000).round(1),'at',np.linalg.norm(q-P,axis=1)[:L.S].argmax())
