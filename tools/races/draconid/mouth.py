"""the draconids' teeth: pointed, uneven, the upper row's tips over the lower lip, two long ones in front; a lower row behind the upper lip"""
import numpy as np
from parts import spine,unit
def rows(G,sex,lift=(0,0,0)):
    from sculpt import LIP,curve; W=np.array([.90,.97,.95] if sex=='f' else [1.,1,1]); L=curve(np.array(LIP)*W,400)+lift; s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(L,axis=0),axis=1))]; t=unit(np.gradient(L,axis=0)); return L,s,unit(np.c_[-t[:,1],t[:,0],t[:,0]*0])
def teeth(G,sex,lift=(0,0,0),low=False):
    L,s,inn=rows(G,sex,lift); out=[]; rng=np.random.default_rng(3+low); k=1. if sex=='m' else .8; x=.35 if not low else .75
    while x<s[-1]*(.80 if not low else .76):
        i=np.searchsorted(s,x); big=np.exp(-((x-2.4)/.5)**2)+.6*np.exp(-((x-6.)/.5)**2) if not low else .8*np.exp(-((x-1.7)/.4)**2); h=((.62 if not low else .50)+(.75 if not low else .35)*big+.12*rng.uniform(-1,1))*k*(1-.38*np.clip((x/s[-1]-.42)/.3,0,1)); r=.24+.13*big-.04*low
        for sg in(1,-1):
            b=L[i]+inn[i]*.02+[0,0,.56] if not low else L[i]+inn[i]*.55+[0,0,-.45]; dd=(np.array([0,0,-1.])-inn[i]*.22) if not low else np.array([0,0,1.])+inn[i]*.10; q=spine(b,dd,[0,.3,0],h+(.3 if not low else .15),r,flat=.9,curl=.2,rows=8,m=8,kind='tooth',sharp=.9); q['p']=q['p']*[sg,1,1]; out.append(q)
        x+=.95+.45*big+rng.uniform(0,.35)
    return out
def whole(G,sex):
    "gums of the lizard-kin's rule with these teeth in them: two rows (upper, lower), each {p,f,low,groups,c}"
    from lizard import teeth_of; rw=[]
    for q in teeth_of(G):
        n=[g for g in q['groups'] if g==8]; m=8*len(n); f=np.asarray(q['f']); P=[q['p'][:m]]; F=[f[(f<m).all(1)]]; C=[q['c'][:m]]; gr=list(n); o=m
        for t in teeth(G,sex,low=q['low']):
            P.append(t['p']); F.append(t['t']+o); z=np.clip(t['al']/.5,0,1)[:,None]; C.append(np.array((.33,.24,.15))*(1-z)+np.array((.72,.66,.52))*z); gr.append(len(t['p'])); o+=len(t['p'])
        rw.append(dict(p=np.vstack(P),f=np.vstack(F),low=q['low'],groups=gr,c=np.vstack(C),kind='tooth'))
    return rw
