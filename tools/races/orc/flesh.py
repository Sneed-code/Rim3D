"""The woman's muscles as shapes, drawn over the pictures' own lines (half width and row of the front and of the back picture, px; radius px; height mm).
The body's points carry what they are close enough together to carry; the relief picture carries the rest, so both add up to the same form and nothing is painted."""
import numpy as np,lab as L,ref,solve as Q,relief as R
S=L.S
FRONT=[([(0,445),(0,512)],6,-3.5),([(0,535),(0,590)],7,-1.5),([(32,462),(33,463)],17,5),([(28,491),(29,492)],15,4),([(22,545),(24,580)],20,3),([(6,478),(50,470)],7,-3),([(6,503),(48,500)],7,-2.5),([(50,452),(58,480),(48,505),(42,545),(36,585)],9,-4),([(66,470),(74,500)],10,3),([(70,533),(80,545)],14,4),([(86,550),(62,568),(44,590)],8,-4),([(0,522),(0,526)],5,-3),
 ([(10,300),(55,297),(95,292)],5,4),([(20,290),(52,287)],7,-2),([(0,301),(0,305)],6,-2.5),([(29,262),(12,298)],5,4),([(0,330),(0,362)],7,-4),([(105,345),(112,375)],8,-3),
 ([(82,690),(74,740),(62,800)],17,4),([(114,690),(116,800)],17,3.5),([(97,715),(94,790),(86,832)],9,-3.5),([(52,795),(50,848)],18,6.5),([(34,842),(50,874),(68,864),(78,842)],7.5,-4.5),([(18,700),(34,770),(28,825)],10,-3),
 ([(86,866),(87,872)],13,7),([(89,900),(90,906)],12,3.5),([(64,882),(70,914),(88,938)],8,-4.),([(107,850),(111,905),(101,934)],8,-3.5),([(82,834),(100,832)],8,-2.),
 ([(97,950),(99,1010),(97,1115)],9,3),([(58,948),(78,985),(86,1045)],9,-4.5),([(58,985),(62,1012)],15,5.5),([(124,960),(125,1025)],15,4),([(95,1125),(97,1168)],6,3),([(83,1135),(88,1165)],8,-1.8),([(108,1135),(106,1165)],8,-1.8)]
BACK=[([(56,352),(42,420)],15,4),([(20,268),(40,298)],12,3.5),([(40,262),(80,270)],7,-2.5),([(26,480),(60,500)],18,3),([(0,250),(0,455)],7,-4.5),([(20,385),(14,440)],10,3.5),([(50,300),(62,328)],16,5),([(72,275),(100,295)],9,-2.5),([(94,278),(98,284)],16,3),([(34,345),(66,342)],8,-2.5),
 ([(12,556),(40,573),(74,568),(92,552)],8,-5.),([(44,520),(50,530)],28,4),([(57,600),(57,690)],10,-2.8),([(37,615),(36,685)],13,3.5),([(80,615),(78,685)],13,3.5),([(46,702),(46,726)],7,-2.5),([(84,702),(82,726)],7,-2.5),
 ([(50,785),(52,825)],16,5.5),([(89,778),(87,812)],15,5),([(70,740),(69,832)],8,-3.5),([(46,846),(66,853)],9,-3.),([(76,846),(94,834)],9,-3.),([(75,895),(75,950)],7,2.5),([(65,905),(66,950)],7,-1.8),([(86,905),(85,950)],7,-1.8)]
ARMS=[([(98,378),(135,402),(148,385)],8,-4),([(120,425),(121,470)],16,4.5),([(100,480),(118,500),(132,485)],7,-4),([(140,405),(146,465)],8,-3),([(152,495),(159,560)],13,4),([(130,500),(138,560),(149,620)],7,-3.5)]
ARMB=[([(74,300),(80,318),(98,312),(112,290)],7,-4),([(88,320),(90,365)],10,4),([(103,330),(100,370)],11,4),([(112,335),(112,385)],7,-3),([(117,418),(119,422)],8,3),([(135,430),(130,480)],9,3)]
def field(q,n,arm,hand,head,soft=0.):
    "metres outwards at these points; soft: smallest radius (px of the front picture) the points can carry, by point"
    m=np.zeros(len(q)); soft=np.broadcast_to(soft,(len(q),)); f=np.c_[abs(q[:,0])*ref.SF,Q.to_px(q,'front')[:,1]]; b=np.c_[abs(q[:,0])*ref.SS,Q.to_px(q,'back')[:,1]]; fr=np.clip((-n[:,1]-.02)/.40,0,1); bk=np.clip((n[:,1]-.02)/.40,0,1); arm_=np.clip(arm/.3,0,1)*(1-hand); tr=(1-np.clip(arm/.3,0,1))
    for T,xy,w,k in((FRONT,f,fr*tr*(1-head),1.),(BACK,b,bk*tr*(1-head),ref.SS/ref.SF),(ARMS,f,fr*arm_,1.),(ARMB,b,bk*arm_,ref.SS/ref.SF)):
        ok=np.nonzero(w>.004)[0]; x=xy[ok]; s=soft[ok]*k; o=np.zeros(len(ok))
        for pts,r,h in T:
            a=np.array(pts,float); rm=max(r,s.max()); i=np.nonzero(((x>a.min(0)-3*rm)&(x<a.max(0)+3*rm)).all(1))[0]
            if len(i): R_=np.maximum(r,s[i]); o[i]+=np.exp(-(R.seg(x[i],pts)/R_)**2)*h*(r/R_)**.6
        m[ok]+=o*w[ok]*.001
    return m
def spacing(q):
    "each point's distance to its neighbours, metres"
    E=L.H.edges; E=E[(E<S).all(1)]; d=np.linalg.norm(q[E[:,0]]-q[E[:,1]],axis=1); return np.bincount(E[:,0],d,S)/np.maximum(np.bincount(E[:,0],minlength=S),1)
def parts():
    import body as Y; return Y.arm,Y.hand,np.clip(Y.wh/.3,0,1)
def onbody(P,k=1.25):
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; n=L.H.smooth(Q.normals(q),2); n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-9; m=field(q,n,*parts(),soft=1.0*spacing(q)*ref.SF); m=.5*(m+m[Q.MIR]); P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],n*(m*k)[:,None]); return P,m*k
def feet(P,bigger=1.10):
    "toes down on the ground, the whole foot a little stouter"
    P=P.copy(); J=L.joints(P)
    for s,sg in(('_l',1),('_r',-1)):
        a=J['foot'+s]; e=np.nonzero((P[:S,2]<a[2]+.03)&(P[:S,0]*sg>0))[0]; w=np.clip((a[2]-.005-P[e,2])/.05,0,1)[:,None]; fl=P[e,2].min(); c=np.array([a[0],a[1],fl]); P[e]=P[e]+w*(P[e]-c)*(np.array([bigger,1+.6*(bigger-1),1.])-1)
        y=P[e,1]; ball=a[1]-.085*bigger; g=np.linspace(y.min(),ball,9); low=np.array([P[e][(abs(y-v)<.012),2].min() for v in g])-fl; low[-1]=0; k=y<ball; P[e[k],2]-=np.interp(y[k],g,low)*.9; print('toes were off the ground, mm',np.round(low*1000).tolist())
    return P
