"""how deep the draconids' own parts (tail, horns, crest, ear fins, muzzle) go into the body, every frame of the recorded motions; before the
game's give-way rule (docs/design/no-clipping.md) has done anything. python3 clipcheck.py m|f"""
import sys,os,numpy as np,figure as F,parts; from lib import *; from scipy.spatial import cKDTree
from clips import turns_of
sex=sys.argv[1]; Bd,K,G,Pb,P,N,cc,tips,_,_=F.shape(sex,.55 if sex=='f' else 0.); W=Bd.W; B={b:p*100 for b,p in Bd.B.items()}
NG=vnorm(G['Y'],G['T']); H=[(p['kind'],p['p']-cc) for p in parts.horns(sex,G['lift'])+parts.crest(sex,G,NG)+parts.ears(sex,G,NG)]
NB=F.MAIN; dom=np.array([NB[i] for i in W.argmax(1)]); near=lambda *k:np.array([any(x in b for x in k) for b in dom])
head,hand=near('head'),near('hand','thumb','index','middle','ring','pinky'); leg=near('calf','foot','ball'); rest=near('spine','clavicle','upperarm','lowerarm','hand','thigh'); belly=near('spine_01','spine_02','pelvis'); 
def into(p,Q,NQ,lim=9.):
    d,i=cKDTree(Q).query(p,distance_upper_bound=lim/100); ok=np.isfinite(d); s=np.zeros(len(p)); s[ok]=((Q[i[ok]]-p[ok])*NQ[i[ok]]).sum(1); return max(s.max(),0)*100
W_={}
for c in sorted(os.listdir('clips')):
    n=c[:-4]; r=[]
    for k in range(8):
        T=turns_of(Bd,n,k); q,Am=Bd.pose(Pb,T,K['S'],long=F.LONG[sex]); Nq=vnorm(q,Bd.T); M=F.bone_mats(Bd); rig=lambda p,b:p/100@M[b][0].T+M[b][1]; hq=[rig(p,'head') for _,p in H]; cl,rr=F.hang(sex,M['pelvis'],B['tail_01']/100*[0,1,1],q[:,2].min(),q[leg]); rr=rr/100 if rr.max()>1 else rr; g=slice(70,None)
        d,i=cKDTree(cl[g]).query(q[leg]); dh,ih=cKDTree(cl[g]).query(q[hand]); ho=np.vstack([p for (k_,_),p in zip(H,hq) if k_=='horn']); cr=np.vstack([p for (k_,_),p in zip(H,hq) if k_!='horn'])
        r.append([max((rr[g][i]-d).max(),0)*100,max((rr[g][ih]-dh).max(),0)*100,into(ho,q[rest],Nq[rest]),into(cr,q[rest],Nq[rest]),into(q[hand],q[head],Nq[head])])
    r=np.array(r); print(f'{sex} {n:14}'+'  '.join(f'{a} {v.max():4.1f} ({(v>2).sum()}/8)' for a,v in zip(('tail-leg','tail-hand','horn-body','crest/ears-body','hand-head'),r.T)),flush=True)
