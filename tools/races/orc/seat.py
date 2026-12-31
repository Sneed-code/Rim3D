"""Sets a fitted body on the skeleton the game has: MakeHuman's own, its shoulders further out, its arms longer, its hands and feet bigger (RaceArt.h's reach), and
nothing else moved. The fit was free to put flesh anywhere; here every limb is laid along the bone that will swing it. SEX=m python3 seat.py"""
import numpy as np,lab as L,ref,kinds as K,joints as J
from extras import ids
S=L.S; s=ref.SEX; B=L.base(s); W=L.W; BN=L.BN
APART=dict(m=dict(Massive=(.0400,.0140),BigBoned=(.0160,.0080)),f=dict(Massive=(.0372,.0130),BigBoned=(.0149,.0074)))[s]      # BodyBuild.h
use=K.morphs(**K.USUAL[s]); ARM=sum(use[k]*v[0] for k,v in APART.items()); LEG=sum(use[k]*v[1] for k,v in APART.items())
def sim(a,b,w):
    "the turn, size and shift that lay a on b"
    w=w/w.sum(); ca,cb=w@a,w@b; X,Y=a-ca,b-cb; U,D,V=np.linalg.svd((X*w[:,None]).T@Y); d=np.sign(np.linalg.det(V.T@U.T)); R=V.T@np.diag([1,1,d])@U.T; k=(D*[1,1,d]).sum()/(w@(X**2).sum(1)); return R,k,cb-k*R@ca
j0=lambda q:{b:q[v].mean(0) for b,v in L.H.joint_verts.items()}
P=np.load('orc1.npy' if s=='m' else 'bodyf.npy'); a=j0(B); F=J.fix(B,P); f=j0(F)
grp=lambda b:'hand' if b.startswith(('hand','thumb','index','middle','ring','pinky')) else 'foot' if b.startswith(('foot','ball')) else 'arm' if b.startswith(('upperarm','lowerarm')) else 'leg' if b.startswith(('thigh','calf')) else 'mid'
hw=lambda g,sd:W[:S][:,[i for i,b in enumerate(BN) if grp(b)==g and b.endswith(sd)]].sum(1)
hand=sim(B[:S],P[:S],np.where(hw('hand','_l')>.9,1.,0)+1e-12); foot=sim(B[:S],P[:S],np.where(hw('foot','_l')>.9,1.,0)+1e-12)
up=np.linalg.norm; armL=(up(f['lowerarm_l']-f['upperarm_l'])+up(f['hand_l']-f['lowerarm_l']))/(up(a['lowerarm_l']-a['upperarm_l'])+up(a['hand_l']-a['lowerarm_l']))
# the wrist by the hand itself: the ring there is too narrow to trust
REACH=dict(arm=round(float(np.clip(f['upperarm_l'][0]-a['upperarm_l'][0]-ARM,0,.05)),4),armLength=round(float(np.clip(armL,.97,1.16)),4),hand=round(float(np.clip(hand[1],.9,1.36)),4),finger=1.,foot=round(float(np.clip(foot[1],.9,1.25)),4))
def goal():
    g=dict(a)
    for sd,sg in(('_l',1),('_r',-1)):
        o=np.array([sg*(ARM+REACH['arm']),0,0]); A,E_,H_=(a[x+sd] for x in('upperarm','lowerarm','hand')); g['upperarm'+sd]=A+o; g['lowerarm'+sd]=g['upperarm'+sd]+(E_-A)*REACH['armLength']; g['hand'+sd]=g['lowerarm'+sd]+(H_-E_)*REACH['armLength']
        for b in BN:
            if b.endswith(sd) and grp(b)=='hand' and b in a: g[b]=g['hand'+sd]+(a[b]-H_)*REACH['hand']*(1)
            if b.endswith(sd) and grp(b)=='leg' or b=='foot'+sd: g[b]=a[b]+[sg*LEG,0,0]
        g['ball'+sd]=g['foot'+sd]+(a['ball'+sd]-a['foot'+sd])*REACH['foot']
    return g
G=goal()
def seat(q):
    "a fitted figure (skin and helpers) laid on the game's bones"
    o=np.zeros_like(q); 
    for i,b in enumerate(BN):
        w=W[:,i:i+1]
        if not w.any(): continue
        g=grp(b); sd=b[-2:]; sg=1 if sd=='_l' else -1; flip=np.array([sg,1,1])
        if g in('hand','foot'):
            R,k,t=hand if g=='hand' else foot; R=R*np.outer(flip,flip); t=t*flip; root=('hand' if g=='hand' else 'foot')+sd; size=REACH[g]; m=((q-t)@R)/k; x=G[root]+(m-a[root])*size
        elif g in('arm','leg'):
            kid={'upperarm':'lowerarm','lowerarm':'hand','thigh':'calf','calf':'foot'}[b[:-2]]+sd; u,v=f[b],f[kid]
            if kid[:4] in('hand','foot'): R,k,t=hand if kid[0]=='h' else foot; R=R*np.outer(flip,flip); t=t*flip; v=k*R@a[kid]+t
            if b[:-2] in('lowerarm','calf'): pass
            R=L.rot(v-u,G[kid]-G[b]); l0,l1=up(v-u),up(G[kid]-G[b]); ax=(v-u)/l0; r=q-u; h=(r@ax)[:,None]; tt=np.clip(h/l0,0,1); r=r+ax*(tt*(l1-l0)); x=G[b]+r@R.T
        else:
            kid=[x for x in BN if L.par[x]==b and x in f and grp(x)=='mid' and x[-2:] not in('_l','_r')]; r0=(f[b]-a[b]) if b in f and b in a else np.zeros(3)
            if kid and b in f: c=kid[0]; r1=f[c]-a[c]; ax=a[c]-a[b]; tt=np.clip(((q-f[b])@ax)/(ax@ax),0,1)[:,None]; r=r0+(r1-r0)*tt
            else: r=np.tile(r0,(len(q),1))
            if sd in('_l','_r'): r=np.tile((f['spine_03']-a['spine_03'])*.5+(f['neck_01']-a['neck_01'])*.5,(len(q),1))
            x=q-r*[0,1,1]
        o+=w*x
    none=W.sum(1)<.5; o[none]=q[none]
    for b,v in L.H.joint_verts.items():
        if b in G: o[v]=B[v]+G[b]-a[b]
    return o
if __name__=='__main__':
    print(REACH,'builds bring',round(ARM,4),round(LEG,4)); Z=seat(F); np.save(f'seat_{s}.npy',Z); print('moved cm, mean',(np.linalg.norm(Z-F,axis=1)[:S].mean()*100).round(1),'lowest',Z[:S,2].min().round(3),B[:S,2].min().round(3),'highest',Z[:S,2].max().round(3),P[:S,2].max().round(3)); h=j0(J.fix(B,Z))
    for b in('neck_01','head','upperarm_l','lowerarm_l','hand_l','thigh_l','calf_l','foot_l'): print('  left over at',b,((h[b]-G[b])*100).round(1))
    import cmpbody
