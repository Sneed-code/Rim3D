"what lies behind the lids and the lips: it follows the rim it hangs from and draws in behind it, so it never comes through the skin"
import numpy as np,lab as L,rails as RA,json,solve as Q
S=L.S; p=RA.p0; IDS=json.load(open('ids.json'))
nb=[[] for _ in range(S)]
for a,b in RA.E: nb[a].append(b); nb[b].append(a)
def flood(start,ring):
    seen=np.zeros(S,bool); st=[start]; seen[start]=1
    while st:
        v=st.pop()
        for w in nb[v]:
            if not seen[w] and not ring[w]: seen[w]=1; st.append(w)
    return seen
def loop(ids,cost): 
    o=[]
    for a,b in zip(ids,ids[1:]+ids[:1]): o+=RA.path(a,b,cost).tolist()
    r=np.zeros(S,bool); r[o]=1; return r
_new=np.ones(S)*20; _new[13340:13380]=1
def setup():
    E=[]
    rim=loop([13376,13353,13352,13370,13372],_new); 
    e=flood(8011,rim); E.append((rim,e)); m=Q.MIR; E.append((np.isin(np.arange(S),m[rim]),np.isin(np.arange(S),m[e])))
    c=np.where(RA.LIPS,1,50.); r=np.r_[RA.path(IDS['low_top'],7302,c),RA.path(IDS['up_low'],7302,c)]; r=np.r_[r,m[r]]; ring=np.zeros(S,bool); ring[r]=1; E.append((ring,flood(693,ring))); return E
SETS=setup(); REC=RA.LIPS&(p[:,1]>p[RA.CORNER,1]+.0012)&(np.abs(p[:,0])>.018)
def tuck(q,pull=(.8,.8,.45)):
    "q: posed or rest skin points after a fit -> with the insides carried along"
    q=q.copy(); q0=p
    # the lips' own corners, folded in: they go with the lips just in front of them, a little deeper
    i=np.nonzero(REC)[0]; r=np.nonzero(RA.LIPS&~REC&(np.abs(p[:,0])>.018))[0]; d,j=Q.cKDTree(q0[r]).query(q0[i],k=8); w=1/np.maximum(d,5e-4)**2; w/=w.sum(1,keepdims=True); q[i]=q0[i]+((q[r]-q0[r])[j]*w[...,None]).sum(1)+[0,.002,0]
    for (ring,inn),k in zip(SETS,pull):
        r=np.nonzero(ring)[0]; i=np.nonzero(inn)[0]; d,j=Q.cKDTree(q0[r]).query(q0[i],k=min(10,len(r))); w=1/np.maximum(d,1e-3)**2; w/=w.sum(1,keepdims=True); D=q[r]-q0[r]; near=(D[j]*w[...,None]).sum(1); mean=D.mean(0); far=np.clip(d[:,0]/.007,0,1)[:,None]
        a=q0[i]+near*(1-far)+mean*far; c=q[r].mean(0)+[0,.016 if k==.8 else .035,0]; q[i]=a+(c-a)*k*far
    return q
if __name__=='__main__': print([(a.sum(),b.sum()) for a,b in SETS],np.nonzero(SETS[0][0])[0])
