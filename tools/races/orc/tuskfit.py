"""The men's tusks, measured off the pictures (show4.TUSK), as numbers the game's own rule takes (tools/races/orc_tusks.json, read by tools/races/parts.py):
each tooth's line in millimetres from the bit of lower lip it stands behind, and how thick it is. SEX=m python3 tuskfit.py"""
import json,copy,numpy as np,lab as L,ref,faces as F,carry as C,seat,show4,head as h
from scipy.spatial import cKDTree
S=L.S; B=L.base('m'); T=copy.deepcopy(show4.TUSK); out=[]
lip=[int(np.linalg.norm((L.H and __import__('mh_races').Head(L.H,B)).to(B[:S])-np.array([sg*2.,-.6,-8.2]),axis=1).argmin()) for sg in(1,-1)]
near=np.linalg.norm(B[:S]-B[lip].mean(0),axis=1)<.045
for n in('m0','m1','m2','m3'):
    t=T[n]; f=F.Face(n); q=C.carry(np.load(f'face_{n}.npy'),B); s=seat.seat(q); R,k,sh=seat.sim(q[:S],s[:S],near.astype(float)); r=np.linalg.norm(q[:S][near]@(k*R).T+sh-s[:S][near],axis=1); print(n,'the mouth moves in one piece to mm',round(r.max()*1000,2),'size',round(k,3),'root',lip)
    one={}
    for key,rad in(('line','r'),('small','rs')):
        if not t.get(key): continue
        a=np.array(t[key][0]); ln=[tuple(a+[-2,17,13])]+t[key]; pts=np.array([f.p(*v) for v in ln])@(k*R).T+sh; one[key]=[[round(float(x),2) for x in p] for p in (pts-s[lip[0]])*1000]; one[rad]=round(t[rad]*1000*k,2)
    for c in('ivory','root'):
        if c in t: one[c]=t[c]
    out.append(one)
json.dump(dict(lip=lip,men=out),open(L.R+'tools/races/orc_tusks.json','w'),indent=1); print(json.dumps(out)[:1500])
