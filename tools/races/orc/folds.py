"""The flesh of the orc's face: knots, pads and folds, drawn once in the first head's own pixels (half width, row | side column, side row), radius px, height mm.
The nine heads are one skin, so a fold drawn on one stands at the same place of all; each head says how strongly it wears each group."""
import numpy as np,lab as L,ref,solve as Q,head as h,rails as RA,inner,faces as F
S=L.S
FR=dict(
 brow=[([(18,186),(25,200),(22,212)],9,5.),([(0,184),(0,212)],5,-3.),([(52,194),(76,204)],9,3.)],
 fore0=[([(0,179),(20,176),(54,172)],4.5,-3.),([(0,166),(42,163)],4.5,-2.),([(0,172),(46,167)],4,1.3),([(30,150),(64,152)],16,1.5)],
 fold=[([(28,231),(38,254),(55,283),(66,299)],5,-5.5),([(43,242),(57,263),(71,285)],8,4.),([(40,232),(53,239),(67,262),(76,284)],4.5,-3.)],
 cheek=[([(70,239),(90,241)],13,5.),([(88,272),(96,308)],13,-4.),([(34,230),(48,234),(62,231)],4,-2.2)],
 muzzle=[([(18,274),(44,284)],13,3.5),([(0,266),(0,284)],5,-1.5),([(28,240),(31,250)],5,1.5)],
 lip=[([(0,319),(22,325),(50,337),(74,345)],8,-5.),([(87,313),(89,327),(80,338)],6,3.),([(97,328),(88,352)],6,-2.5)],
 throat=[([(98,332),(80,374),(42,426),(12,458)],12,7.),([(116,362),(88,420),(62,452)],10,-5.),([(0,410),(0,440)],9,3.)],
 chin=[([(0,334),(8,344)],13,5.),([(25,360),(28,366)],12,2.5),([(0,352),(0,376)],5,-2.)])
SD=dict(
 cheek=[([(186,650),(215,647),(242,643)],8,3.5),([(208,612),(232,602)],12,-3.),([(224,690),(214,728),(222,746)],14,3.),([(196,688),(184,722)],10,-3.)],
 neck=[([(300,745),(262,815)],32,5.),([(282,735),(248,785),(214,835)],13,7.),([(246,745),(206,792)],10,-4.),([(300,760),(262,830)],10,-4.)])
# each head's own knots and lines of the brow, in its own pixels
OWN=dict(
 m0=[([(0,180),(12,177),(26,174),(54,172)],5,-2.6),([(0,166),(44,163)],5,-1.6),([(5,188),(9,202),(17,214)],5,-2.2),([(37,190),(41,204)],5,-1.4),([(25,196),(27,206)],8,2.)],
 m1=[([(0,140),(18,137),(46,133)],5,-3.),([(0,120),(50,119)],5,-1.8),([(11,150),(7,163),(14,177),(24,184)],5,-3.5),([(26,160),(34,176)],5,-1.8),([(20,160),(18,172)],9,4.),([(48,146),(70,150)],9,2.)],
 m2=[([(0,163),(26,158),(52,160)],5,-1.8),([(0,150),(40,148)],5,-1.3),([(7,178),(11,194)],5,-2.6),([(17,170),(24,188)],5,-1.2),([(34,172),(54,168)],5,-1.2)],
 m3=[([(0,136),(22,133),(56,134)],5,-3.),([(0,122),(52,119)],5,-2.6),([(0,108),(48,106)],5,-2.),([(0,94),(40,93)],6,-1.3),([(9,150),(5,166),(13,183)],5,-3.),([(32,150),(38,168)],5,-2.2),([(22,150),(20,164)],8,2.5)])
def seg(p,t):
    d=np.full(len(p),1e9); t=np.array(t,float); t=t if len(t)>1 else np.r_[t,t]
    for a,b in zip(t[:-1],t[1:]): u=np.clip(((p-a)@(b-a))/max((b-a)@(b-a),1e-9),0,1); d=np.minimum(d,np.linalg.norm(p-a-u[:,None]*(b-a),axis=1))
    return d
def field(p,n,groups=None,rmin=0,extra=()):
    "p,n: points and normals on the first head, in the pictures' pose -> metres in or out"
    f=F.Face('m0'); H=f.h; row=H['eye']-(p[:,2]-f.z0)*f.k; a=np.c_[abs(p[:,0])*f.k,row]; b=np.c_[(p[:,1]-f.y0)*f.k+H['root'],np.interp(row,f._f,f._s)]; m=np.zeros(len(p)); u=np.clip((-n[:,1]-.02)/.3,0,1)*(p[:,1]<f.y(248)); v=np.clip((abs(n[:,0])-.25)/.35,0,1)*np.where(b[:,1]>735,1,p[:,1]<f.y(246))
    for D,x,w in((FR,a,u),(SD,b,v)):
        for g,T in D.items():
            k=1. if groups is None else groups.get(g,1.)
            for t,r,hh in T: R=max(r,rmin); m+=np.exp(-(seg(x,t)/R)**2)*hh*k*w/1000
    return m
MASK=None
# the women's: finer, drawn once on f0 and carried to the others by their own rows and width
WOMAN=[([(5,158),(7,174)],4,-1.6),([(14,157),(17,169)],7,1.6),([(24,168),(44,160),(62,161)],5.5,1.6),([(52,207),(72,194)],9,2.6),([(46,234),(66,220)],9,-2.2),([(27,226),(37,247)],4.5,-1.3),([(6,250),(22,254)],3.5,1.5),([(0,263),(19,262)],6,1.8),([(0,277),(17,277)],5,-1.8),([(0,238),(0,245)],3,-1.),([(38,258)],4,-1.2),([(0,294)],12,1.8),([(60,270),(42,296)],8,1.6),([(20,222)],4,1.2),([(27,215),(26.5,230)],3,-1.4)]
def carry(n,T,frm='f0'):
    a,b=F.HEADS[frm],F.HEADS[n]; r=lambda h:[h['eye']-60,h['brow'][1][1],h['eye'],h['wing'][1],h['mid']['base'][-1][1]-np.interp(h['mid']['base'][-1][1]-370,*np.array(h['off'],float).T),h['low'][0][1],h['lowedge'][0][1],h['eye']+h['k']*.104]; ra,rb=r(a),r(b); g=b['zyg'][0]/a['zyg'][0]; q=b['k']/a['k']
    return [([(x*g,float(np.interp(y,ra,rb))) for x,y in t],R*q,hh) for t,R,hh in T]
def woman(P,n,k=1.):
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; f=F.Face(n); nn=Q.normals(q); a=np.c_[abs(q[:,0])*f.k,f.h['eye']-(q[:,2]-f.z0)*f.k]; w=np.clip((-nn[:,1]-.02)/.3,0,1)*(q[:,1]<f.y(f.h['root']))*np.where(h.EARS,0,1.)
    for r,i in inner.SETS[:2]: w[i|r]=0
    w[inner.REC]=0; m=np.zeros(S)
    for t,r,hh in carry(n,WOMAN): m+=np.exp(-(seg(a,t)/r)**2)*hh*w/1000*k
    nn=L.H.smooth(nn,2); nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-9; P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],nn*m[:,None]); return P
def add(P,P0,k=1.,groups=None,own=None):
    "P: a head on the body; P0: the first head, for the places"
    global MASK
    if MASK is None:
        MASK=np.ones(S)
        for r,i in inner.SETS: MASK[i|r]=0
        MASK[inner.REC]=0; MASK=MASK*np.where(h.EARS,0,1)
    q0,_=L.pose(P0,ref.turns(P0)); q0=q0[:S]; q,A=L.pose(P,ref.turns(P)); q=q[:S]; m=field(q0,Q.normals(q0),groups,rmin=5)*MASK*k; n=L.H.smooth(Q.normals(q),2); n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-9
    if own:
        f=F.Face(own); a=np.c_[abs(q[:,0])*f.k,f.h['eye']-(q[:,2]-f.z0)*f.k]; w=np.clip((-Q.normals(q)[:,1]-.02)/.3,0,1)*(q[:,1]<f.y(f.h['root']))*MASK
        for t,r,hh in OWN[own]: m+=np.exp(-(seg(a,t)/r)**2)*hh*w/1000
    P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],n*m[:,None]); return P
