import numpy as np,cv2,lab as L,ref,solve as Q,sys
S=Q.S; BN=L.BN; idx=lambda f:[i for i,b in enumerate(BN) if f(b)]
wh=L.W[:S][:,idx(lambda b:b=='head')].sum(1); fing=L.W[:S][:,idx(lambda b:any(k in b for k in('index','middle','ring','pinky','thumb')))].sum(1); hand=L.W[:S][:,idx(lambda b:b.startswith('hand'))].sum(1)+fing
arm=L.W[:S][:,idx(lambda b:b.startswith(('upperarm','lowerarm')))].sum(1)+hand; left=Q.p0[:,0]>0
F=Q.F; fa=lambda m:F[m[F].all(1)]
# side picture: the near arm's own outline, walked so that outside is on the right-hand side... sign says
ARM=[([(150,235),(146,262),(152,300),(150,345),(152,385),(163,420),(166,450),(150,485),(138,505),(118,522),(102,540)],1),   # front edge, downward
     ([(282,215),(291,250),(291,290),(281,330),(268,365),(252,400),(243,430),(222,470),(200,500),(180,530),(167,560)],-1)]     # back edge
P0=ref.start(1.15,2.); 
def stage(P,n,far,lap,log=1,neck=False):
    T=ref.turns(P); q,A=L.pose(P,T); q=q[:S]; nr=Q.normals(q); rows=[]
    use=(wh<(.93 if neck else .35))&(hand<.25)
    for v in('front','back'):
        m=Q.rmask(v); rP,rN=Q.contour(m); top=dict(front=222,back=165)[v]; k=(rP[:,1]>top)|(neck&(rP[:,1]>dict(front=163,back=146)[v])); rows+=Q.match(q,nr,v,np.where(use)[0],fa(wh<(2 if neck else .6)),rP[k],rN[k],m.shape,far)
    m=Q.rmask('side'); rP,rN=Q.contour(m); k=(rP[:,1]>205)|(neck&(rP[:,1]>143)&(rP[:,0]>200)); bod=use&(arm<.3); r2=Q.match(q,nr,'side',np.where(bod)[0],fa((wh<(2 if neck else .6))&(arm<.5)),rP[k],rN[k],m.shape,far)
    # where the arm is the outline in the picture the trunk is not bound to it
    px=Q.to_px(q,'side'); r2=[r for r in r2 if not(px[r[0],1]>205 and px[r[0],1]<300 and px[r[0],0]<175 and px[r[0],1]<240)]
    rP,rN=Q.lines(ARM); al=(arm>.5)&left&(hand<.6); r3=Q.match(q,nr,'side',np.where(al&use)[0],fa((arm>.3)&left&(hand<.5)),rP,rN,m.shape,far)
    rows+=r2+r3
    face=None if not neck else np.clip((wh-.8)/.15,0,1)
    D=Q.sym(Q.solve(rows,lap=lap,lock=face)); e=np.abs([r[2] for r in rows]); print(n,'rows',len(rows),'mean gap cm',round(e.mean()*100,2),'move max',round(np.linalg.norm(D,axis=1).max()*100,1),flush=True)
    d=np.einsum('vji,vj->vi',A[:S],D); return d,D
if __name__=='__main__':
    P=P0.copy()
    for n,(far,lap) in enumerate([(.10,40),(.08,30),(.07,20),(.05,12),(.04,8),(.03,5),(.03,3),(.03,3)]):
        d,D=stage(P,n,far,lap); P[:S]+=d; h=Q.cKDTree(P0[:S]).query(P0[S:])[1]; P[S:]+=d[h]
    np.save('body1.npy',P); q,_=L.pose(P,ref.turns(P)); ref.sheet(q,'s1.png')
