"""the neck between the shaped head and the shaped body, to the sheet's outlines; the head is carried higher and further forward than a person's"""
from asm import *
LIFT=dict(m=(0,1.4,7.0),f=(0,-.6,5.2))
def lifted(sex):
    import asm
    Bd=Body(sex); z=np.load(f'w/b_{sex}.npz'); G=pickle.load(open(f'w/G_{Bd.name}.pkl','rb')); V=G['V']; w=ss(-19,-9,V[:,2]-.25*(V[:,1]-5)); L=np.array(LIFT[sex])
    G['Y']=G['Y']+w[:,None]*L; G['ye']=G['ye']+L; G['noseat']=G['noseat']+L; G['corner']=G['corner']+L; G['lift']=L; return Bd,G,z['P']+(G['Y']-V)/100.
PTS=dict(m=dict(front=[(36,92),(37,100),(42,110),(52,117),(66,123)],frontside=[(606,106),(612,114),(614,122),(607,132),(597,139)],back=[(677,80),(683,92),(691,105),(699,117),(707,130)]),
         f=dict(front=[(19,604),(19,612),(22,622),(30,627)],frontside=[(614,598),(615,606),(614,614),(608,624),(602,632)],back=[(658,585),(660,597),(665,608),(671,620),(676,632)]))
def fitneck(sex):
    Bd,G,P=lifted(sex); S={**SIZE[sex],'head':HEAD[sex]}; T=turns(Bd,A[sex]); nk=np.clip(Bd.ix('neck')+Bd.ix('spine_03','clavicle')*ss(-26,-21,G['V'][:,2])*ss(11,8,np.abs(G['V'][:,0])),0,1)*ss(-9.5,-12.5,G['V'][:,2]-.35*np.maximum(G['V'][:,1]-3,0)); nk=Bd.smooth(nk,4)
    for it in range(7):
        q,Am=Bd.pose(P,T,S,long=LONG[sex]); n=vnorm(q,Bd.T); W=views(Bd,q)[:2]; rows=[]
        for w in W:
            px=w.px(q); J_=w.px(Bd.M['neck_01'][2][None])[0]; K_=np.array(SK[sex][w.v]['neck_01'],float)+([w.c,0] if w.v=='front' else 0); sh=(J_-K_)*[1. if w.v=='side' else 0,1.]
            for nm,sg in((('front',1),('front',-1)) if w.v=='front' else (('frontside',0),('back',0))):
                C=np.array(PTS[sex][nm],float)
                if sg: C=C*[sg,1]+[w.c,0]
                C=C+sh
                t=np.gradient(C,axis=0); nn=np.c_[-t[:,1],t[:,0]]; nn/=np.linalg.norm(nn,axis=1)[:,None]; o=np.array([sg,-.4]) if sg else np.array([-1,0] if nm=='frontside' else [1,-.3]); nn*=np.sign(nn@o)[:,None]
                fn=np.c_[n@w.r,-(n@w.u)]; e=np.where((nk>.3)&(np.abs(n@w.d)<.55))[0]
                for u in np.linspace(0,len(C)-1,22):
                    c=np.array([np.interp(u,range(len(C)),C[:,a]) for a in(0,1)]); m=nn[int(round(u))]; k=e[(fn[e]@m>.6)]
                    if not len(k): continue
                    dv=c-px[k]; al=np.abs(dv@np.array([-m[1],m[0]])); g=dv@m; kk=np.where(al<9)[0]
                    if not len(kk): continue
                    b=kk[np.argmin(al[kk]+np.abs(g[kk])*.0-(px[k[kk]]@m)*.6)]; rows.append((k[b],w.r*m[0]-w.u*m[1],g[b]/w.S))
        print(sex,it,sh.round(1),len(rows),np.percentile(np.abs([r[2] for r in rows])*1e3,[50,90]).round(1)); D=solve(Bd,rows,60.,1.5,1e-3,60*(1-ss(0,.5,nk)))*.8; P=P+Bd.sym(np.linalg.solve(Am,D[...,None])[...,0])
    wl=nk*.5
    for _ in range(6): P=P+wl[:,None]*(Bd.Wd@P-P)
    q,Am=Bd.pose(P,T,S,long=LONG[sex]); pickle.dump(dict(G=G,P=P,q=q,S=S),open(f'w/W_{sex}.pkl','wb')); return Bd,G,P,q
if __name__=='__main__':
    s=sys.argv[1]; Bd,G,P,q=fitneck(s); c=briefs(Bd,q); q=covered(Bd,q,c); overlay(Bd,q,views(Bd,q),f'w/s1_{s}.jpg',col=c); qclay.sheet([qclay.shot(q,Bd.T,(0,0,q[:,2].min()+1.),y,8,2.2,700,col=c) for y in(40,140,-90)],3,f'w/t1_{s}.jpg')
