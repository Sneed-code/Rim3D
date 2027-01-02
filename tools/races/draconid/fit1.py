"""fit the trunk and limbs to the sheet's outlines. out: w/b_<sex>.npz P (bind), q (posed)"""
from fit0 import *
SK=dict(m=dict(front=dict(pelvis=(0,285),neck_01=(0,115),head=(0,78),upperarm=(53,150),lowerarm=(119,222),hand=(145,292),thigh=(45,290),calf=(55,372),foot=(67,465)),
               side=dict(pelvis=(638,285),neck_01=(655,118),head=(645,80),thigh=(638,290),calf=(628,375),foot=(650,465))),
        f=dict(front=dict(pelvis=(0,772),neck_01=(0,622),head=(0,590),upperarm=(56,643),lowerarm=(82,708),hand=(103,768),thigh=(38,780),calf=(48,860),foot=(62,965)),
               side=dict(pelvis=(637,772),neck_01=(652,620),head=(645,590),thigh=(637,780),calf=(628,862),foot=(652,965))))
SEG=[('pelvis','neck_01'),('neck_01','head'),('upperarm','lowerarm'),('lowerarm','hand'),('thigh','calf'),('calf','foot')]
HAND=dict(m=[(690,258),(694,275),(690,296),(678,318),(673,338)],f=[(678,748),(686,765),(685,780),(680,794),(669,806),(667,830)])
def boxes(sex,v,p):
    x,y=p[:,0],p[:,1]
    if v=='front': return (y>100)&(y<470) if sex=='m' else (y>608)&(y<968)
    if sex=='m': return ((x<640)&(y>108)&(y<282))|((x>660)&(y>100)&(y<212))|((x<640)&(y>345)&(y<462))|((x>640)&(x<690)&(y>352)&(y<440))
    return ((x<640)&(y>606)&(y<638))|((x<640)&(y>688)&(y<752))|((x>650)&(y>606)&(y<700))|((x<640)&(y>835)&(y<960))|((x>645)&(x<680)&(y>845)&(y<935))
def sheet(sex,v,w,J):
    "the sheet's outline moved onto this skeleton: px points, normals, own segment"
    m=refmask(sex,v); P,N=contour(m)
    if v=='side':
        h=np.array(HAND[sex],float); t=np.gradient(h,axis=0); n=unit(np.c_[-t[:,1],t[:,0]]); n*=np.sign(n[:,:1]); P,N=np.r_[P,h],np.r_[N,n]; k=np.r_[boxes(sex,v,P[:-len(h)]),np.ones(len(h),bool)]; P,N=P[k],N[k]
    else: k=boxes(sex,v,P); P,N=P[k],N[k]
    s=SK[sex][v]; sg=np.sign(P[:,0]-w.c) if v=='front' else np.ones(len(P)); dd=[];tt=[]
    for a,b in SEG:
        if a not in s: continue
        for side in (('_l',) if a not in('pelvis','neck_01') else ('',)):
            A_=np.array(s[a],float)*1; B_=np.array(s[b],float); 
            A2=np.c_[w.c+sg*A_[0],np.full(len(P),A_[1])] if v=='front' else np.tile(A_,(len(P),1)); B2=np.c_[w.c+sg*B_[0],np.full(len(P),B_[1])] if v=='front' else np.tile(B_,(len(P),1))
            t=np.clip(((P-A2)*(B2-A2)).sum(1)/((B2-A2)**2).sum(1),0,1.0); d=np.linalg.norm(P-(A2+t[:,None]*(B2-A2)),axis=1)
            if a in('upperarm','lowerarm') and v=='side': continue
            mj=lambda b,g:J[b] if b in('pelvis','neck_01','head') else J[b+('_l' if g>0 else '_r')]
            Ma=np.array([mj(a,g) for g in (1,-1)]); Mb=np.array([mj(b,g) for g in(1,-1)]); ii=(sg<0).astype(int); q=Ma[ii]+t[:,None]*(Mb[ii]-Ma[ii])
            if v=='side' and a not in('pelvis','neck_01'): q=(Ma[0]+Ma[1])/2+t[:,None]*((Mb[0]+Mb[1])-(Ma[0]+Ma[1]))/2
            dd.append(d); tt.append(q-(A2+t[:,None]*(B2-A2)))
    dd=np.array(dd); tt=np.array(tt); w_=np.exp(-dd/8.)*(dd<dd.min(0)+25); w_/=w_.sum(0); return P+(w_[...,None]*tt).sum(0),N,dd.argmin(0)
def match(q,n,w,verts,F,rP,rN,far,agree=.75):
    px=w.px(q); mm=mmask(px,F); mP,mN=contour(mm); E=verts[np.abs(n[verts]@w.d)<.5]; tr=KT(px[E]); rt=KT(np.c_[rP,rN*25]); mt=KT(np.c_[mP,mN*25]); R_=[]
    for a,b,na,nb,fl in((mP,rP,mN,rN,0),(rP,mP,rN,mN,1)):
        dist,i=(rt if not fl else mt).query(np.c_[a,na*25]); qq=b[i]; ok=((na*nb[i]).sum(1)>agree)&(np.linalg.norm(a-qq,axis=1)<far*w.S)
        m_,t_,nn=(a[ok],qq[ok],nb[i][ok]) if not fl else (qq[ok],a[ok],na[ok]); dd,v=tr.query(m_); k=dd<9
        for vi,x,y,nr in zip(E[v[k]],px[E[v[k]]],t_[k],nn[k]): R_.append((vi,w.r*nr[0]-w.u*nr[1],(y-x)@nr/w.S))
    return R_
def solve(Bd,rows,lap,mem,keep,lock):
    S=Bd.n; I,J,V_,b=[],[],[],[]
    for k,(v,d,g) in enumerate(rows):
        for a in range(3): I.append(k);J.append(3*v+a);V_.append(d[a])
        b.append(g)
    C=sp.coo_matrix((V_,(I,J)),shape=(len(b),3*S)).tocsr(); M=C.T@C+sp.kron(lap*Bd.BIL+mem*Bd.MEM+sp.diags(keep+lock),sp.identity(3))
    return sl.splu(M.tocsc(),permc_spec='MMD_AT_PLUS_A',diag_pivot_thresh=0.,options=dict(SymmetricMode=True)).solve(C.T@np.array(b)).reshape(S,3)
def bones2(Bd): return {b:Bd.M[b][2] for b in MAIN}
def protect(Bd):
    "1 on the parts that only follow their surroundings (never shaped on their own)"
    g=Bd.grp('genital','penis','labia','testic','scrot','clit','vag') if 0 else np.zeros(Bd.n); return g
def run(sex,log=1):
    Bd=Body(sex); P=start(Bd); T=turns(Bd,A[sex]); hh=np.maximum(Bd.ix('hand','thumb','index','middle','ring','pinky'),np.maximum(Bd.ix('foot','ball'),Bd.ix('head'))); H=ss(.35,.9,hh); limb=Bd.ix('upperarm','lowerarm','thigh','calf')
    # the groin and the breasts only follow their surroundings: a harmonic carry, never matched to an outline
    p0=Bd.p; cen=(np.abs(p0[:,0])<.075*(1 if sex=='m' else .9))&(p0[:,2]<Bd.B['thigh_l'][2]-.0)&(p0[:,2]>Bd.B['thigh_l'][2]-.24)&(Bd.ix('pelvis','thigh')>.5); br=Bd.grp('breast')>.05 if sex=='f' else np.zeros(Bd.n,bool); own=cen|br
    for it in range(12):
        q,Am=Bd.pose(P,T,SIZE[sex],long=LONG[sex]); n=vnorm(q,Bd.T); W=views(Bd,q)[:2]; M=bones2(Bd); vs=np.where((H<.3)&~own)[0]
        rows=[]
        for w in W:
            J={b:w.px(M[b][None])[0] for b in MAIN}; rP,rN,seg=sheet(sex,w.v,w,J); FF=[f for f in Bd.F if max(hh[list(f)])<.9]
            vv=vs if w.v=='front' else vs[Bd.ix('upperarm','lowerarm','clavicle')[vs]<.3]; ff=FF if w.v=='front' else [f for f in FF if Bd.ix('upperarm','lowerarm')[list(f)].max()<.3]
            rows+=match(q,n,w,vv,ff,rP,rN,.22 if it<4 else .12)
        gap=np.array([abs(r[2]) for r in rows])
        if log: print(sex,it,len(rows),'gap mm',np.percentile(gap*1e3,[50,90]).round(1),flush=True)
        if it<5: # a limb grows round its bone
            a_=np.zeros((Bd.n,3)); wsum=np.zeros(Bd.n)
            for b,c in[(x+s,y+s) for s in('_l','_r') for x,y in(('upperarm','lowerarm'),('lowerarm','hand'),('thigh','calf'),('calf','foot'))]:
                u=unit(M[c]-M[b]); wi=Bd.W[:,MAIN.index(b)]; a_+=wi[:,None]*(q-M[b]-((q-M[b])@u)[:,None]*u); wsum+=wi
            a_/=np.maximum(wsum,1e-6)[:,None]; r=np.linalg.norm(a_,axis=1); rr=[(v,g/max(r[v],.02)) for v,d,g in rows if limb[v]>.6]; c=np.zeros(Bd.n); t=np.zeros(Bd.n); np.add.at(c,[v for v,_ in rr],1); np.add.at(t,[v for v,_ in rr],[x for _,x in rr]); f=ss(.2,.9,limb)
            K=sp.diags(c+1e-4+20*(1-f))+25*Bd.MEM; k=sl.spsolve(K.tocsc(),t); D=np.clip(k,-.3,.5)[:,None]*a_*f[:,None]*.8
            rows2=[x for x in rows if limb[x[0]]<.4]; D+=solve(Bd,rows2,200.,4.,1e-3,30*H+30*ss(.3,.8,limb))*.7
        else: D=solve(Bd,rows,[60,60,30,30,20,20,15][it-5],1.5,1e-3,30*H)*.8
        d=Bd.sym(np.linalg.solve(Am,D[...,None])[...,0]); P=P+d
    q,_=Bd.pose(P,T,SIZE[sex],long=LONG[sex]); np.savez(f'w/b_{sex}.npz',P=P,q=q); return Bd,P,q
def briefs(Bd,q):
    "clay pictures wear the sheet's underwear: colour by point"
    p=Bd.p; z=Bd.B['thigh_l'][2]; col=np.tile([.4,.4,.38],(Bd.n,1)); m=(Bd.ix('pelvis','thigh','spine_01')>.5)&(p[:,2]<z+.075)&(p[:,2]>z-.02-.22*ss(.17,.03,np.abs(p[:,0]))) ; col[m]=.03
    if Bd.sex=='f': col[(Bd.grp('breast')>.02)|((np.abs(p[:,2]-Bd.p[Bd.grp('breast')>.3][:,2].mean())<.035)&(Bd.ix('spine')>.6))]=.03
    return col
def covered(Bd,q,col):
    "for pictures: the underwear as cloth lying over the body, smooth and a little off the skin"
    m=(col[:,0]<.1).astype(float); q=q.copy(); m=np.maximum(m,Bd.Wd@m); x=q.copy()
    for _ in range(160): x=np.where(m[:,None]>.3,Bd.Wd@x,q)
    n=vnorm(x,Bd.T); return q*(1-m[:,None])+m[:,None]*(x+n*.006)
if __name__=='__main__':
    Bd,P,q=run(sys.argv[1]); overlay(Bd,q,views(Bd,q),f'w/s1_{sys.argv[1]}.jpg')
