"""A step back towards the pictures: the shapes that set the women apart were laid on too strongly (jaws boxy, lips pouting). Once, on face_f*.npy: SEX=f python3 calm.py f0 .."""
import sys,numpy as np,lab as L,ref,solve as Q,faces as F,head as h,own; from own import b
S=L.S; LESS=dict(f0=.35,f1=.6,f2=.55,f3=.35,f4=.25)
for n in sys.argv[1:]:
    P=np.load(f'old/face_{n}.npy'); f=F.Face(n); q,A=L.pose(P,ref.turns(P)); q=q[:S]; d=np.zeros((L.NV,3))
    for t,w in own.CHAR[n].items():
        if t.startswith(('head-','chin-','l-cheek','r-cheek')): d-=L.H.target(t,w*LESS[n])
    for t in('mouth-upperlip-volume-decr','mouth-lowerlip-volume-decr'): d+=L.H.target(t,.42)
    d=Q.sym(L.B.metres(d)[:S]); d*=(~h.EARS)[:,None]*np.clip((f.y(f.h['root']+16)-q[:,1])/.03,0,1)[:,None]*np.clip((q[:,2]-f.z(f.h['eye']+130))/.02,0,1)[:,None]; P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],d); np.save(f'face_{n}.npy',P); print(n,round(np.linalg.norm(d,axis=1).max()*1000,1),'mm')
