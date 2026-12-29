"one measured head on the race's body"
import sys,json,numpy as np,lab as L,ref,solve as Q,head as h,rails as RA,inner,faces as F,relief as R,headview as V
S=L.S; IDS=json.load(open('ids.json'))
def plainskull(face):
    "where hair hides the skull: the plain body's own, scaled to this face (its height by eye to chin, its depth by ear to brow, its width by the cheeks)"
    m=face.marks(); r=face.rails()[0]; e=(BASE[IDS['eye_in']]+BASE[IDS['eye_out']])/2; E=(m['eye_in']+m['eye_out'])/2; chin=r[('chin','chin_un')][0]; gl=r[('fore_hi','glab')]
    gz=(E[2]-chin[2])/(e[2]-BASE[IDS['chin'],2]); gx=m['zyg'][0]/BASE[IDS['zyg'],0]; root=BASE[IDS['e_root'],1]; gy=(m['e_root'][1]-gl[-1][1])/(root-BASE[IDS['glab'],1])
    return lambda v:np.c_[BASE[v,0]*gx,m['e_root'][1]+(BASE[v,1]-root)*gy,E[2]+(BASE[v,2]-e[2])*gz]
def hairline(face,m):
    "the forehead and skull drawn on under the hair"
    g=plainskull(face); v=path_top(); t=g(v); a=np.array(m[('fore_hi','glab')][0]); T=np.array([0,a[1]+.040,t[:,2].max()-.012]); m[('fore_hi','glab')]=[T,np.array([0,a[1]+.017,a[2]+.6*(T[2]-a[2])]),*m[('fore_hi','glab')]]
    return g,v,t+(T-t[0])*np.linspace(1,0,len(v))[:,None]**2
def paths(face):
    m,f=face.rails(); f['browlow']=[g+np.array([0,0,w]) for g,w in zip(f['browlow'],(0,.001,.0035,.004,.002))]; c=np.where(RA.LIPS,1,50.); P=dict(brow=(IDS['rid_in'],IDS['rid_out'],None),browtop=(IDS['rid_tin'],RA.near(57,-133,838),None),browlow=(RA.near(16,-155,830),RA.near(50,-140,829),None),dome=(IDS['crown'],IDS['skull'],None),low=(IDS['low_top'],RA.CORNER,c),up=(IDS['up_low'],RA.CORNER,c))
    if 'top' not in face.h: under=hairline(face,m)
    o=[(path_top() if b=='nape' else RA.path(IDS[a],IDS[b],RA.MID),t) for (a,b),t in m.items()]
    for k,t in f.items(): o.append((RA.border(k=='upedge') if k.endswith('edge') else RA.path(*P[k]),t))
    if 'top' not in face.h:
        g,v,t=under; o.append((v,[*t])); d=RA.path(IDS['crown'],IDS['skull'],None); o.append((d,[*g(d)]))
    a,b=np.array(f['low'][-1],float),face.marks()['jaw_out']; u=(b-a)/np.linalg.norm(b-a); o.append((np.array([7129,7139,7435,11757,11770,11818,11786]),[a+u*s+np.array([g,0,0]) for s,g in((0,0),(.0035,.0006),(.008,.0015),(.014,.002),(.021,.002))]))
    return o
EARTOP=np.array([12048,12047,12025,12024,12014,12012,12015]); EARBACK=np.array([12015,12021,12016,12022,12018,12017,12029,12030,12031,12028,12027,12019])
_top=[(96,632,256),(98,620,254),(101,611,260),(110,606,273),(130,599,292),(150,591,312),(170,584,332),(184,581,348),(188,584,355)]
_back=[(188,584,355),(186,593,353),(176,610,345),(166,628,335),(156,643,325),(144,658,313),(130,668,300),(118,676,288),(110,684,280),(103,688,270),(98,684,261),(96,676,259)]   # half width, side row, side column
_topf=[(80,560,250),(80,552,255),(85,545,261),(94,540,268),(107,535.5,279),(124,530.5,300),(139,525,320),(153,520,336),(162,519,344),(165.5,522,348.5)]
_backf=[(165.5,522,348.5),(163,528,346),(153,538,337),(139,554.5,325),(127.5,569.5,317),(114,585,307),(100,597,295),(90,605.5,281),(85,612.5,273),(78,617,265),(72,616,257),(70,609,253)]
def earrails(face):
    "the ear's rim as drawn on the first head's side view, carried to another head by its own five ear marks"
    wo=ref.SEX=='f'; f0=F.Face('f0' if wo else 'm0'); a,b=f0.marks(),face.marks(); ks=[k for k in a if k[:2]=='e_']; A=np.array([a[k] for k in ks]); B=np.array([b[k] for k in ks]); ca,cb=A.mean(0),B.mean(0); X=A-ca; Y=B-cb; U,s,Vt=np.linalg.svd(Y.T@X); R=U@np.diag([1,1,np.linalg.det(U@Vt)])@Vt; g=(s*[1,1,np.linalg.det(U@Vt)]).sum()/(X**2).sum(); M=g*R+np.linalg.solve(X.T@X+3e-4*np.eye(3),X.T@(Y-g*X@R.T)).T
    P=lambda T:np.array([(np.array([w/f0.k,f0.y(x),f0.z(r-378 if wo else np.interp(r,f0._s,f0._f))])-ca)@M.T+cb for w,r,x in T]); return [(EARTOP,P(_topf if wo else _top)),(EARBACK,P(_backf if wo else _back))]
def lids():
    r=np.nonzero(inner.SETS[0][0])[0]; r=r if RA.p0[r,0].mean()>0 else np.nonzero(inner.SETS[1][0])[0]; nb=inner.nb; s=set(r.tolist()); a=r[RA.p0[r,0].argmin()]; b=r[RA.p0[r,0].argmax()]
    z=RA.p0[[a,b]]; up=[]; 
    for sg in(1,-1):
        c=np.full(S,60.); line=np.interp(RA.p0[r,0],z[:,0],z[:,2]); c[r]=np.where(sg*(RA.p0[r,2]-line)>-3e-4,1,30); up.append(RA.path(int(a),int(b),c))
    return up
LIDS=lids()
def lidrails(face):
    m=face.h; i,o,u,l=[np.array(m[k][:3],float) for k in('eye_in','eye_out','lid_up','lid_low')]; mid=lambda a,b,t,dy,dx:a+(b-a)*t+np.array([0,dy,dx]); op=1.35 if ref.SEX=='f' else 0; u=u+[0,-.5+op*1.6,0]; l=l+[0,3.-op,0]
    return [(LIDS[0],[face.p(*v) for v in(i,mid(i,u,.5,-1.6,-1.),u+[0,-1.,0],mid(u,o,.55,-2.4,-3.),o)]),(LIDS[1],[face.p(*v) for v in(i,mid(i,l,.5,.9,-1.),l,mid(l,o,.55,1.2,-3.),o)])]
def rows(q,face,w=1.5,wm=1.6):
    out=[]
    def put(i,a,w):
        for A in range(3): out.append((i,np.eye(3)[A],(a-q[i])[A],w))
        if abs(RA.p0[i,0])>4e-4:
            j=Q.MIR[i]; b=a*[-1,1,1]-q[j]
            for A in range(3): out.append((j,np.eye(3)[A],b[A],w))
    for v,t in paths(face)+earrails(face)+lidrails(face):
        l=np.r_[0,np.cumsum(np.linalg.norm(np.diff((RA.p0+POINTED)[v],axis=0),axis=1))]
        for i,a in zip(v,RA.along(t,l/l[-1])): put(i,a,w)
    for k,a in face.marks().items():
        if k in IDS and k[:2]!='e_' and k not in('lid_up','lid_low','eye_in','eye_out'): put(IDS[k],a,wm*(.7 if k[:2]=='e_' or k in('cheek','under','skull','skull_f','temple') else 1))
    if 'skull' not in face.h:
        for k in('skull','skull_f'): put(IDS[k],plainskull(face)(np.array([IDS[k]]))[0],wm*.7)
    return out
TOP=np.where(np.abs(RA.p0[:,0])<4e-4,1.,60.)
def path_top():
    a=RA.path(IDS['fore_hi'],IDS['crown'],RA.MID); b=RA.path(IDS['crown'],IDS['nape'],RA.MID); return np.r_[a,b[1:]]
def calm(q,face,rounds=10,k=.5):
    "the skin between the measured lines drawn taut, so no fold is left that nobody asked for"
    fix=np.zeros(S,bool)
    for v,t in paths(face): fix[v]=1; fix[Q.MIR[v]]=1
    for n in face.marks():
        if n in IDS: fix[IDS[n]]=1; fix[Q.MIR[IDS[n]]]=1
    for r,i in inner.SETS: fix|=r|i
    z=np.clip((q[:,2]-float(ref.fz(ref.NECKZ[1])))/.02,0,1)*(~h.EARS)*(~fix); q=q.copy()
    for _ in range(rounds): q+=k*(L.H.smooth(q,1)-q)*z[:,None]
    e=h.EARS.astype(float).copy(); e[np.r_[EARTOP,EARBACK]]=0; e=np.minimum(e,e[Q.MIR])
    for _ in range(1): q+=.5*(L.H.smooth(q,1)-q)*e[:,None]
    return q
def ear(P,face):
    g=face.marks(); o=h.goal; 
    try:
        h.goal=lambda m:g[next(k for k,v in h.MARK.items() if v is m)]; return h.ear_piece(P,IDS)
    finally: h.goal=o
BASE=L.base(ref.SEX)[:S]; _dz=float(BASE[IDS['lid_up'],2]-RA.p0[IDS['lid_up'],2])
POINTED=L.MR.shapes(L.H,'drow','m')['ears'][:S]
def fresh(P,face):
    "the plain man's own clean head, stretched as a whole to the measures, set on the race's neck"
    a=[];b=[]
    for v,t in paths(face):
        l=np.r_[0,np.cumsum(np.linalg.norm(np.diff(RA.p0[v],axis=0),axis=1))]; g=RA.along(t,l/l[-1]); a+=[BASE[v],BASE[v]*[-1,1,1]]; b+=[g,g*[-1,1,1]]
    for k,g in face.marks().items():
        if k in IDS and k[:2]!='e_': a+=[BASE[IDS[k]][None],BASE[IDS[k]][None]*[-1,1,1]]; b+=[g[None],g[None]*[-1,1,1]]
    a,b=np.concatenate(a),np.concatenate(b); ca,cb=a.mean(0),b.mean(0); X=a-ca; M=np.linalg.solve(X.T@X+1e-4*np.eye(3),X.T@(b-cb)).T
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; n=(BASE+POINTED-ca)@M.T+cb; w=np.clip((BASE[:,2]-_dz-.690)/.045,0,1); w=w*w*(3-2*w)*(np.abs(RA.p0[:,0])<.14); w=np.where(h.EARS|(BASE[:,2]-_dz>.76),(np.abs(RA.p0[:,0])<.14)*1.,w); w=L.H.smooth(w,3)[:,None]
    P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],(n-q)*w); return P
def fit(P,face,laps=(1.,.4,.12),ears=True):
    P=fresh(P,face); pass
    if ears: P=ear(P,face)
    for lap in laps:
        q,A=L.pose(P,ref.turns(P)); q=q[:S]; lock=np.clip((float(ref.fz(ref.NECKZ[0]))-q[:,2])/.03,0,1)+(np.abs(q[:,0])>.22); pairs=[(a,b,(q[b]-q[a])*.8,.8) for a,b in h.weld()]
        D=Q.sym(Q.solve(rows(q,face),lap=lap,keep=.002,lock=lock,pairs=pairs)); D=inner.tuck(calm(q+D,face))-q; P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],D)
        if lap>.3: 
            w=np.clip((P[:S,2]-.60)/.03,0,1)*(~h.EARS)*.0; 
    m=face.marks(); q,_=L.pose(P,ref.turns(P)); e={k:round(float(np.linalg.norm(q[IDS[k]]-v))*1000,1) for k,v in m.items() if k in IDS}; print(face.name,'left mm',max(e.items(),key=lambda x:x[1]),round(np.mean(list(e.values())),2)); return P
def jobs(q,face,tag,views=('front','side','q')):
    k=face.k*2; z=face.z0-.045; y=face.y0-.03; J=[]
    for v in views: J.append(dict(p=q,view=v if v!='q' else (35,0),out=f'/tmp/h_{tag}{v[0]}.png',centre=(y if v=='side' else 0.,z),scale=k,size=(700 if v!='side' else 650,700),sub=1))
    return J
def refs(face):
    "the sheet's own pictures cut the same way as jobs()"
    from PIL import Image; import grid; f=Image.open(grid.SRC[face.name][0]).convert('RGB'); h_=face.h; cy=h_['eye']+.045*face.k; cx=h_['root']-.03*face.k; ys=float(np.interp(cy,face._f,face._s)); w=1400/4/2; w2=1300/4/2
    a=Image.new('RGB',(2000,1200),(255,255,255)); a.paste(f,(0,0)); return a.crop((int(h_['cx']-w),int(cy-w),int(h_['cx']+w),int(cy+w))).resize((1400,1400),Image.LANCZOS),a.crop((int(cx-w2),int(ys-w),int(cx+w2),int(ys+w))).resize((1300,1400),Image.LANCZOS)
def sheet(face,tag,out,views=('front','side','q')):
    from PIL import Image; r=refs(face); T=[]
    for i,v in enumerate(views):
        m=Image.open(f'/tmp/h_{tag}{v[0]}.png').convert('RGBA'); w=Image.new('RGBA',m.size,(255,)*4); w.alpha_composite(m)
        if i<2: T.append(r[i])
        T.append(w.convert('RGB'))
    T=[t.resize((t.width*700//t.height,700)) for t in T]; W=Image.new('RGB',(sum(t.width for t in T),T[0].height)); x=0
    for t in T: W.paste(t,(x,0)); x+=t.width
    W.save(out)
def big(n,views='fqs',out='/tmp/z.png'):
    from PIL import Image
    o=Image.new('RGB',(3000,1000))
    for i,v in enumerate(views):
        a=Image.open(f'/tmp/h_{n}{v}.png').convert('RGBA'); w=Image.new('RGBA',a.size,(255,)*4); w.alpha_composite(a); o.paste(w.convert('RGB').resize((1000,1000)),(1000*i,0))
    o.resize((2000,667)).save(out)
def outline(q,face):
    "the front view's own outline from cheekbone to chin: the sides of the face moved out or in as a whole"
    T=face.h['outline']; H0=face.h['eye']; z=face.z(np.array([r for _,r in T],float)); w=np.array([w*(1+.045*np.clip((r-H0-55)/20,0,1)) for w,r in T])/face.k; f=(~h.EARS)&(q[:,1]<face.y(face.h['root']-6))&(q[:,2]>z[-1]-.002)&(q[:,2]<z[0]+.03); q=q.copy(); H_=face.h; jr=[(0,-6),(H_['gonion'][1]-14,-6),(H_['gonion'][1],-10),(H_['jaw'][1],-54),(H_['jaw_fr'][1],-100),(face.h['outline'][-1][1]+3,-120)]; jy=np.interp(H_['eye']-(q[:,2]-face.z0)*face.k,*np.array(jr,float).T); f&=(q[:,1]-face.y0)*face.k<jy+5
    for _ in range(3):
        g=np.linspace(z[-1],z[0],40); i=np.nonzero(f)[0]; sil=np.array([np.sort(np.abs(q[i[np.abs(q[i,2]-a)<.004],0]))[-2:].mean() for a in g]); want=np.interp(g,z[::-1],w[::-1]); s=np.clip(want/sil,.8,1.35); s=np.convolve(np.r_[[s[0]]*3,s,[s[-1]]*3],np.ones(7)/7,'valid')
        r=np.interp(q[:,2],g,s,left=1.,right=1.); r=1+(r-1)*np.clip((z[0]+.03-q[:,2])/.03,0,1); u=np.clip((np.abs(q[:,0])/np.interp(q[:,2],g,want)-.30)/.5,0,1); u=u*u*(3-2*u)*np.clip((face.y(face.h['root']+4)-q[:,1])/.03,0,1)*(~h.EARS)*np.clip((q[:,2]-z[-1]+.012)/.012,0,1); q[:,0]*=1+(r-1)*u
    return q
def woman(P,face):
    q,A=L.pose(P,ref.turns(P)); q=q[:S]; o=q.copy(); q=outline(q,face)
    # a forehead without a keel
    w=np.clip((q[:,2]-face.z(face.h['brow'][1][1]-14))/.014,0,1)*(~h.EARS); 
    w*=np.clip((face.y(face.h['root']-30)-q[:,1])/.03,0,1)
    w*=np.clip((.050-np.abs(q[:,0]))/.035,0,1); d=L.H.smooth(q,60)-q; d=d-L.H.smooth(L.H.smooth(d,60)*1.,60); q+=.75*d*np.array([0,1,1])*L.H.smooth(w,6)[:,None]
    # the ear's point: on its mark, and pointed
    m=face.marks(); 
    for sg in(1,-1):
        e=np.nonzero(h.EARS&(q[:,0]*sg>0))[0]; tip=e[np.argmax(np.abs(q[e,0]))]; T=m['e_tip']*[sg,1,1]; T=T+(T-(m['e_root']+m['e_lobe'])/2*[sg,1,1])*.045; lo=IDS['e_lobe'] if q[IDS['e_lobe'],0]*sg>0 else Q.MIR[IDS['e_lobe']]; q[e]+=np.exp(-(np.linalg.norm(q[e]-q[lo],axis=1)/.030)**2)[:,None]*(m['e_lobe']*[sg,1,1]+[0,0,-.002]-q[lo]); a=(m['e_root']+m['e_lobe'])/2*[sg,1,1]; ax=q[tip]-a; t=np.clip(((q[e]-a)@ax)/(ax@ax),0,1.1); q[e]+=(T-q[tip])*(t**1.5)[:,None]; u=np.zeros(S); u[e]=np.exp(-(np.linalg.norm(q[e]-q[lo],axis=1)/.012)**2); q0=q.copy(); q=q+(L.H.smooth(q,4)-q)*u[:,None]; q[:,2]-=.0035*u; ax=T-a; t=((q[e]-a)@ax)/(ax@ax); c=a+t[:,None]*ax; k=np.clip((t-.72)/.28,0,1); q[e]=c+(q[e]-c)*(1-.45*k**1.6)[:,None]; print('ear tip off mm',round(np.linalg.norm(T-o[tip])*1000,1))
    P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],Q.sym(q-o)); return P
WEAR=dict(m0=dict(brow=.7,fore0=0),m1=dict(brow=1.0,fore0=0,cheek=1.2,chin=1.4,muzzle=1.3,lip=1.2),m2=dict(brow=.45,fore0=0,muzzle=.6,chin=.7,lip=.8),m3=dict(brow=.8,muzzle=1.1,fore0=0))
if __name__=='__main__':
    import folds,os; B=np.load('bodyf.npy' if ref.SEX=='f' else 'body1.npy')
    for n in sys.argv[1:]:
        f=F.Face(n); P=fit(B,f); np.save(f'bare_{n}.npy',P); P=folds.add(P,np.load('bare_m0.npy'),groups=WEAR.get(n),own=n) if ref.SEX=='m' else folds.woman(woman(P,f),n); np.save(f'face_{n}.npy',P); q,_=L.pose(P,ref.turns(P)); L.clay(jobs(q,f,n)); sheet(f,n,f'c_{n}.png'); big(n,out=f'/tmp/z_{n}.png')
