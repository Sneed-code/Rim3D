import numpy as np,lab as L,ref,solve as Q,headview as V,sys
S=L.S
# name: how it is picked on our head (view, X, Y), then the picture's half width (0 middle), front Y, side X, side Y (None: free); in the enlarged crops' pixels
MARK={
'fore_hi':('m',380,310, 0,290,245,318),'fore_mid':('m',300,385, 0,380,207,405),'fore_low':('m',250,425, 0,425,182,440),'glab':('m',209,465, 0,470,165,478),
'root':('m',243,500, 0,500,182,507),'bridge':('m',225,550, 0,530,155,537),'tip':('m',190,597, 0,562,127,562),'subnas':('m',207,618, 0,600,155,590),
'up_top':('m',198,655, 0,645,120,640),'up_low':('m',203,670, 0,672,118,660),'low_top':('m',199,682, 0,678,100,672),'low_mid':('m',205,700, 0,700,97,690),
'mental':('m',215,725, 0,722,112,712),'chin':('m',214,755, 0,780,100,760),'chin_low':('m',240,795, 0,850,125,812),'chin_un':('m',285,825, 0,868,200,828),
'throat':('m',305,860, 0,None,275,830),'throat2':('m',345,940, 0,None,322,900),'crown':('m',560,287, 0,215,470,240),'back':('m',722,480, 0,None,655,480),'nape':('m',750,570, 0,None,665,590),'occ':('m',690,370, 0,None,610,330),
'eye_out':('f',597,474, 124,498,258,505),'eye_in':('f',537,474, 78,514,222,516),'lid_up':('f',567,462, 100,497,226,500),'lid_low':('f',567,481, 100,511,230,518),
'rid_in':('f',520,430, 42,488,166,488),'rid_mid':('f',570,428, 100,474,155,483),'rid_out':('f',625,440, 172,458,212,468),'rid_top':('f',570,405, 105,440,168,452),'rid_tin':('f',515,405, 40,445,172,455),'over':('f',570,380, 105,400,205,410),'temple':('f',655,430, 205,445,272,440),
'bone':('f',640,530, 190,555,245,560),'zyg':('s',400,560, 232,560,352,560),'under':('f',567,510, 100,545,215,550),
'wing':('f',553,572, 71,566,178,570),'nostril':('f',525,592, 35,580,150,580),'nose_side':('f',515,520, 42,524,172,530),
'mouth':('f',552,678, 170,734,205,700),'tip_side':('f',512,578, 40,556,136,558),'wing_top':('f',545,552, 60,540,163,545),'line_side':('f',520,670, 92,684,124,672),'up_side':('f',520,664, 75,662,130,658),'low_side':('f',520,695, 90,705,115,695),'cheek':('f',590,640, 185,640,235,632),'fold':('f',575,610, 120,620,195,612),
'gonion':('s',420,770, 230,700,385,700),'jaw':('s',330,790, 175,800,270,795),'chin_side':('f',560,760, 100,795,130,772),'jaw_fr':('f',585,800, 98,852,165,822),'jaw_out':('s',360,740, 200,762,300,770),
'skull':('s',550,400, 232,390,480,390),'skull_f':('s',450,340, 212,320,370,330),'skull_t':('f',620,235, 112,240,440,262),'neck':('s',560,690, 255,680,500,690),
'e_tip':('f',769,316, 428,370,582,365),'e_lobe':('f',715,617, 255,630,440,610),'e_root':('f',687,420, 240,450,415,480),'e_low':('f',779,480, 310,540,515,560),'e_up':('f',735,385, 330,415,475,430)}
EARS=np.linalg.norm(L.H.target('l-ear-wing-incr'),axis=1)[:S]>.02; EARS|=EARS[Q.MIR]
def pick(q,n,m):
    v,X,Y=m[:3]; pf=Q.to_px(q,'front'); ps=Q.to_px(q,'side'); f=np.c_[(pf[:,0]-320)*4,pf[:,1]*4]; s=np.c_[(ps[:,0]-90)*4.318,ps[:,1]*4.32]
    if v=='f': c=np.linalg.norm(f-[X,Y],axis=1)+np.where(n[:,1]<-.05,0,40); near=c<c.min()+8; w=np.where(near)[0]; return w[(q[w,1]*600+c[w]).argmin()]
    c=np.linalg.norm(s-[X,Y],axis=1)
    if v=='m': c=c+np.where(abs(q[:,0])<.0015,0,1e3); return c.argmin()
    c=c+np.where((n[:,0]>.2)&(q[:,0]>0)&~EARS,0,90); near=c<c.min()+8; w=np.where(near)[0]; return w[(-q[w,0]*600+c[w]).argmin()]
def goal(m,free=None):
    hw,yf,xs,ys=m[3:]; z=[]
    if yf is not None: z.append(float(ref.fz(yf/4)))
    if ys is not None: z.append(float(ref.sz(ys/4.32)))
    return np.array([hw/4/ref.SF,float(ref.sy(90+xs/4.318)),np.mean(z)])
EAR=None
def ear_piece(P,ids):
    "the ear turned, drawn out and set back as one piece, before the skin round its root is fitted"
    e=np.linalg.norm(sum(L.H.target('l-'+n) for n in('ear-trans-backward',)),axis=1)[:S]; w=np.clip(e/.1,0,1)**1.5
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; n=Q.normals(q); ks=[k for k in MARK if k.startswith('e_')]; a=q[[ids[k] for k in ks]]; b=np.array([goal(MARK[k]) for k in ks])
    ca,cb=a.mean(0),b.mean(0); U,s_,Vt=np.linalg.svd((b-cb).T@(a-ca)); R=U@np.diag([1,1,np.linalg.det(U@Vt)])@Vt; k=(s_*[1,1,np.linalg.det(U@Vt)]).sum()/((a-ca)**2).sum(); X=a-ca; Y=b-cb-k*X@R.T
    M=k*R+np.linalg.solve(X.T@X+2e-4*np.eye(3),X.T@Y).T; print('ear scale',round(k,2),'left',np.round(np.linalg.norm((a-ca)@M.T+cb-b,axis=1)*1000,1))
    w=L.H.smooth(w,1); m=((q-ca)@M.T+cb-q)*w[:,None]; m=m+m[Q.MIR]*[-1,1,1]*(w<1e-6)[:,None]; P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],m); return P
_u=np.linalg.norm(L.H.target('mouth-upperlip-volume-incr'),axis=1)[:S]; _l=np.linalg.norm(L.H.target('mouth-lowerlip-volume-incr'),axis=1)[:S]
def weld():
    "pairs of points where the lips touch"
    u=np.where(_u>_u.max()*.1)[0]; l=np.where(_l>_l.max()*.1)[0]; d,i=Q.cKDTree(Q.p0[l]).query(Q.p0[u]); k=d<.0028; return [(a,b) for a,b in zip(u[k],l[i[k]]) if a!=b]
def fit(P,marks=MARK,lap=.6,w=2.,rounds=1,ids=None,rails=None):
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; n=Q.normals(q); ids=ids or {k:pick(q,n,m) for k,m in marks.items()}
    lockz=np.clip((float(ref.fz(265))-q[:,2])/.03,0,1)+(np.abs(q[:,0])>.2); rows=[]
    if rails is not None:
        import rails as RA; marks={k:m for k,m in marks.items() if m[0]!='m' or k in('crown','back','nape','occ')}; marks={k:m for k,m in marks.items() if k not in RA.DROP}; rows+=RA.rows(q,ids,**rails)
    for k,m in marks.items():
        i=ids[k]; g=goal(m)-q[i]
        for a in range(3): rows.append((i,np.eye(3)[a],g[a],w if not k.startswith('e_') else w*.7))
        if m[0]!='m': 
            j=Q.MIR[i]; g2=goal(m)*[-1,1,1]-q[j]
            for a in range(3): rows.append((j,np.eye(3)[a],g2[a],w if not k.startswith('e_') else w*.7))
    pairs=[(a,b,(q[b]-q[a])*.8,.8) for a,b in weld()]
    D=Q.sym(Q.solve(rows,lap=lap,keep=.002,lock=lockz,pairs=pairs)); r=[np.linalg.norm(goal(m)-q[ids[k]]-D[ids[k]])*1000 for k,m in marks.items()]
    print('left mm: mean',np.round(np.mean(r),1),[(k,round(x,1)) for k,x in zip(marks,r) if x>4]); P=P.copy(); d=np.einsum('vji,vj->vi',A[:S],D); P[:S]+=d; return P,ids
def helpers(P,P0):
    "eyes, teeth, lashes and the clothes' own points go with the skin near them; eyeballs stay round"
    h=Q.cKDTree(P0[:S]).query(P0[S:],k=4); w=1/np.maximum(h[0],1e-4); w/=w.sum(1,keepdims=True); d=((P[:S]-P0[:S])[h[1]]*w[...,None]).sum(1); P[S:]=P0[S:]+d; return P
if __name__=='__main__':
    P0=np.load('head0.npy'); q,_=L.pose(P0,ref.turns(P0)); n=Q.normals(q[:S]); ids={k:pick(q[:S],n,m) for k,m in MARK.items()}; P=ear_piece(P0,ids); print('welded',len(weld()))
    for lap in(1.,.3,.12): P,ids=fit(P,ids=ids,lap=lap)
    np.save('head1.npy',P); q,_=L.pose(P,ref.turns(P)); L.clay(V.jobs(q,'b')); V.paste('b','h1.png',False,True)
