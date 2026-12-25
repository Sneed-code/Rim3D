"""The lizard-kin's head: the pawn's own head points moved onto a real agama's (lizn.py), its muzzle drawn out. Gives the same record as
design.py's design() for the furred kin, so face units, tongue and the rest work alike."""
from kinfit import *; from hum import faces
import qclay
# muzzle: how far it is drawn out; tall: depth of the head; eye: size, move and how far they look sideways; jaw: width of the jaws' hinge
STY={'CreatorFemale':dict(muzzle=1.32,wide=.98,tall=1.23,eye=1.08,emv=(.62,.05,.13),yaw=42,neck=.16,nape=1.2,dew=.6,jaw=.1),
     'CreatorMale':dict(muzzle=1.60,wide=1.11,tall=1.37,eye=1.05,emv=(1.02,.05,.18),yaw=44,neck=.36,nape=2.4,dew=1.6,jaw=.8)}
# the pawn's head (woman's, cm from between the eyes) and the scan's
PAIRS=[((0,-2.55,.3),(0,-2.7,.3)),((0,-3.1,-1.1),(0,-3.9,-1.2)),((0,-4.12,-2.45),(0,-5.2,-2.9)),((0,-4.05,-3.0),(0,-5.65,-3.6)),((0,-2.85,-4.2),(0,-5.6,-4.1)),((0,-3.05,-5.2),(0,-5.4,-4.45)),
((0,-2.45,-5.95),(0,-5.15,-4.75)),((0,-2.4,-6.1),(0,-5.1,-4.85)),((0,-2.4,-6.7),(0,-4.95,-5.2)),((0,-1.85,-7.5),(0,-4.5,-5.6)),((0,-1.85,-8.3),(0,-3.6,-5.95)),((0,-.8,-9.8),(0,-1.5,-6.05)),((0,2,-9.8),(0,2.5,-6.05)),
((0,-2.45,2),(0,-1.4,1.9)),((0,-2.05,4),(0,.4,2.6)),((0,0,8.),(0,3.2,3.4)),((0,5,10.2),(0,6.5,4.1)),((0,12,8.8),(0,10,4.0)),((0,15.6,4.),(0,12.4,2.8)),
((1.5,-2.35,-3.4),(1.8,-4.4,-3.9)),((.9,-3.0,-3.55),(1.15,-5.2,-3.7)),((1.3,-2.75,-2.6),(1.8,-4.1,-2.7)),((2.25,-1.4,-6.1),(5.3,2.0,-3.6)),((1.1,-2.6,-5.93),(2.9,-3.1,-4.65)),((1.1,-2.3,-6.2),(2.8,-3.0,-4.85)),
((1.6,-2.2,-4.9),(3.2,-2.4,-4.0)),((1.2,-1.9,-7.6),(2.7,-2.6,-5.6)),((1.0,-2.4,1.0),(1.8,-1.9,1.1)),((2.9,-1.9,1.75),(4.0,-.7,2.1)),((4.6,-.9,1.4),(4.7,.8,2.6)),((5.3,.5,-2.0),(5.8,2.4,-1.4)),((5.0,1.3,-5.0),(5.9,3.4,-4.1)),
((5.8,3.,3.),(5.0,3.6,2.4)),((5.6,5.2,-6.3),(7.2,7.4,-2.6)),((3.6,3.,-9.4),(5.0,5.,-5.6)),((5.,13.,2.),(4.4,11.3,1.6))]
SKIN='lizskin.npz'
if KIN=='snake':      # the python's (snkn.py): a long flat wedge with a deep jaw, its eyes high on the sides
    SKIN='snkskin.npz'
    # no hood over the eye: a long flat wedge, broad at the jaws, tapering to the snout; round lidless eyes looking out sideways
    STY={'CreatorFemale':dict(muzzle=1.02,wide=.93,tall=1.17,eye=1.14,emv=(.30,.16,-.48),yaw=54,neck=.17,nape=1.0,dew=.5,jaw=.55,crown=2.35,brow=0.,taper=.13,low=.05,lids=1.7,dome=.42,soft=22),
         'CreatorMale':dict(muzzle=1.18,wide=1.12,tall=1.40,eye=1.10,emv=(.80,.18,-.36),yaw=58,neck=.52,nape=1.5,dew=1.5,jaw=1.0,crown=2.6,brow=0.,taper=.08,low=0.,lids=2.1,dome=.36,soft=18)}
    PAIRS=[(a[0],b) for a,b in zip(PAIRS,[(0,-2.7,.4),(0,-4.9,-.2),(0,-8.0,-1.2),(0,-8.7,-2.4),(0,-8.75,-3.5),(0,-8.6,-4.4),(0,-8.2,-4.95),(0,-8.1,-5.05),(0,-7.7,-5.5),(0,-6.8,-6.0),(0,-5.6,-6.3),(0,-2.5,-6.4),(0,2.,-6.4),
        (0,-.9,1.3),(0,.8,1.9),(0,3.6,3.2),(0,7.,4.1),(0,9.2,4.2),(0,11.,4.0),(2.3,-7.2,-2.6),(1.3,-8.2,-3.),(1.9,-7.3,-1.5),(5.5,2.8,-3.3),(2.9,-6.6,-4.5),(2.85,-6.5,-4.65),(3.5,-5.6,-3.2),(3.,-4.6,-6.),
        (1.8,-1.7,.9),(3.7,-.6,1.5),(4.7,1.2,1.6),(5.2,1.4,-1.4),(5.9,3.6,-4.2),(5.4,4.2,2.2),(6.6,6.5,-3.4),(4.6,4.5,-6.),(5.4,10.,2.)])]
def smooth_eye(y): return ss(-.6,-1.8,y)
def scan(S):
    "the scan as this body wears it: both halves alike, muzzle drawn out, set to the eyes. cm"
    Z=np.load(SKIN); p=Z['p']*100; t=Z['t']; k=(p[:,1]<15)&(np.abs(p[:,0])<11)&(p[:,2]>-9)&(p[:,2]<7); K=k[t].all(1); u,i=np.unique(t[K],return_inverse=True); p=p[u]; t=i.reshape(-1,3)
    return p,t
def worn(q,S):
    q=np.asarray(q,float).copy(); y=q[:,1]; q[:,1]=np.where(y<-1.,-1.+(y+1.)*S['muzzle'],y*.98); f=ss(0,-5,y); q[:,0]*=S['wide']*(1+.02*f); q[:,2]=q[:,2]*S['tall']; q[:,2]-=(S['tall']-1)*1.2*f
    q[:,0]+=np.sign(q[:,0])*S['jaw']*np.exp(-((y-7)/4.)**2)*ss(1.5,5.,np.abs(q[:,0]))*ss(2.,-2.,q[:,2])
    if 'taper' in S: f=ss(1.,-8.5*S['muzzle'],q[:,1]); q[:,0]*=1-S['taper']*f; q[:,2]=np.where(q[:,2]>-4.*S['tall'],q[:,2]-(q[:,2]+4.*S['tall'])*S['low']*f,q[:,2])      # narrower and flatter to the snout's tip
    if 'crown' in S: h=np.maximum(q[:,2]-.6,0); q[:,2]-=ss(-3.,3.,q[:,1])*(h-S['crown']*(1-np.exp(-h/S['crown'])))      # the jaw muscles' two humps lie low and round on a head that is carried upright
    if 'dome' in S: q[:,2]+=S['dome']*(1-(q[:,0]/3.6)**2).clip(-1.6)*ss(-1.,3.,q[:,1])*ss(14.,9.,q[:,1])*ss(-1.,2.,q[:,2])      # and between them the crown is round, not a table
    return q
def even(p,t):
    m=cKDTree(p).query(p*[-1,1,1],k=4)[1]; q=(p+p[m].mean(1)*[-1,1,1])/2; return q
def load(sex):
    D=np.load(sex+'.npz'); e=D['eyes_co'].astype(float); c=np.array([0,(e[:,1].min()+e[:,1].max())/2,e[:,2].mean()]); return D,c,faces(D,'body'),(D['body_co']-c)*100.
def vuv(D): uv=np.zeros((len(D['body_co']),2)); uv[D['body_lv']]=D['body_uv']; return uv
def marks(sex,D,V):
    Df,_,_,Vf=(D,None,None,V) if sex=='CreatorFemale' else load('CreatorFemale'); vis=np.load('vis_CreatorFemale.npy'); o=np.where(vis>.15)[0]; i=o[cKDTree(Vf[o]).query([m[0] for m in PAIRS])[1]]
    if sex!='CreatorFemale': h=np.where(V[:,2]>-13)[0]; r,j=cKDTree(vuv(D)[h]).query(vuv(Df)[i]); assert r.max()<.02,r.max(); i=h[j]
    return i
def grow(sel,A,k=1):
    for _ in range(k): sel=sel|((A@sel.astype(float))>0)
    return sel
def fill(X,t,sel,A,order=2):
    L,_=lap(len(X),t); M=(L.T@L if order==2 else -L).tocsr(); i=np.where(sel)[0]; o=np.where(~sel)[0]; Y=X.copy(); Y[i]=sl.spsolve(M[i][:,i].tocsc(),-(M[i][:,o]@X[o])); return Y
def design(sex,**over):
    S={**STY[sex],**over}; D,c,F,V=load(sex); T=tri(F); _,A=lap(len(V),T); mi=marks(sex,D,V); m=cKDTree(V).query(V*[-1,1,1])[1]; vis=np.load('vis_'+sex+'.npy'); x,y,z=V.T; ax=np.abs(x); near=(z>-24)&(ax<13)
    inside=(vis<.07)&near
    p,t=scan(S); p=even(p,t); p=worn(p,S); pn=vnorm(p,t); pv=np.load('lizvis.npy') if os.path.exists('lizvis.npy') else None
    # where the marked points land on the scan as it is worn
    dst=worn([q[1] for q in PAIRS],S); tree=cKDTree(p); j=tree.query(dst)[1]; mid=np.array([q[1][0]<1e-6 for q in PAIRS]); prof=np.where(np.abs(p[:,0])<.25)[0]; jm=prof[cKDTree(p[prof]).query(dst)[1]]; dst=np.where(mid[:,None],p[jm]*[0,1,1],p[j])
    src=V[mi].copy(); src[mid,0]=0; src[~mid,0]=np.abs(src[~mid,0])
    ec=(D['eyes_co']-c)*100; ec=ec[ec[:,0]>0]; ec=(ec.min(0)+ec.max(0))/2; a=np.radians(S['yaw']); Rz=np.array([[np.cos(a),-np.sin(a),0],[np.sin(a),np.cos(a),0],[0,0,1.]]); E=lambda q:(q-ec)@Rz.T*S['eye']+ec+np.array(S['emv'])
    ring=np.vstack([ec+[r*np.cos(b),d,.85*r*np.sin(b)] for b in np.linspace(0,2*np.pi,12,endpoint=False) for r,d in((1.0,-.9),(1.55,-.5))]+[ec,ec+[0,1,0]])
    fix=V[(z<-15)&(z>-24)&(ax<12)][::9]; o=~mid; mir=np.array([-1,1,1])
    a_=np.vstack([src,src[o]*mir,ring,ring*mir,fix]); b_=np.vstack([dst,dst[o]*mir,E(ring),E(ring)*mir,fix]); a_,u=np.unique(a_.round(5),axis=0,return_index=True); b_=b_[u]
    X=V.copy(); X[near]=tps(a_,b_,2e-3)(V[near]); er=np.linalg.norm((np.c_[ax,y,z]-ec)*[1,.6,1.2],axis=1); lids=ss(1.9,1.2,er)
    # laid on to the scan, looser at first
    i=np.where(near)[0]; inv=-np.ones(len(V),int); inv[i]=np.arange(len(i)); tn=inv[T]; tn=tn[(tn>=0).all(1)]; Lp,_=lap(len(i),tn); X0=X[i].copy(); Y=X0.copy(); H=V[i]
    ok=(pn[:,2]>-2); tr=cKDTree(p); w=ss(1.35,2.0,er[i])*ss(-13.5,-10.,H[:,2]+.45*np.maximum(H[:,1]-4,0)*-1*0)*ss(15.5,12.,H[:,1]+.35*np.maximum(-H[:,2],0)); w=np.where(vis[i]<.10,0,w); keep=((er[i]<1.3)|(H[:,2]<-16)).astype(float)*60
    # the skin that was the pawn's ears is let loose and lies down smooth
    earz=(ax>5.4)&(y>4.4)&(y<12.5)&(z>-7.8)&(z<3.2)&near|near&(ax>3)&(y>5)&(y<11.)&(z>-5.8)&(z<1.8)&(vis<.2); w[earz[i]]=0
    for k in range(12):
        al=[60,40,25,15,9,6,4,3,2.2,1.6,1.2,1.0][k]; N=vnorm(Y,tn); d,j=tr.query(Y,k=16); n=pn[j]; d=np.where((n*N[:,None]).sum(2)>.35,d,99); b=d.argmin(1); r=np.arange(len(Y)); d=d[r,b]; q=p[j[r,b]]; n=n[r,b]; ww=w*(d<4.)
        tg=Y+((q-Y)*n).sum(1)[:,None]*n*.85+(q-Y)*.15; mk=np.zeros(len(Y)); mk[inv[mi]]=3*.75**k; mk[inv[m[mi]]]=3*.75**k; M=(al*(Lp.T@Lp)+sp.diags(ww+keep+mk)+1e-4*sp.eye(len(Y))).tocsc(); Y=X0+sl.splu(M).solve(sp.diags(ww)@(tg-X0))
    print(sex,'off the scan (mm)',np.percentile(d[ww>.5]*10,[50,90,99]).round(2)); X[i]=Y; Y=X
    Yl=E((lambda q:np.c_[q[:,:2],ec[2]+(q[:,2]-ec[2])*(1+(S.get('lids',1)-1)*ss(1.42,.95,er))])(np.c_[ax,y,z]))*np.c_[np.where(x<0,-1,1),np.ones((len(V),2))]; q=ss(1.42,1.18,er)[:,None]; Y=Y*(1-q)+Yl*q
    Wd=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A; dz=0 if sex=='CreatorFemale' else -.95
    nose=near&(ax>.28)&(ax<2.0)&(y<-1.9)&(z<-2.1+dz)&(z>-3.95+dz)|near&inside&(ax<2.2)&(y<2)&(z>-3.9+dz)&(z<-1+dz)
    for sel in(earz,nose):       # the pawn's ears and nostrils: closed over, and laid on to the scan, eardrum and all
        Y=fill(Y,T,sel,A,1)
        for k in range(4):
            e_=np.where(sel)[0]; d,j=tr.query(Y[e_]); g=np.zeros_like(Y); g[e_]=(p[j]-Y[e_])*(d<3.)[:,None]*.8
            for _ in range(6): g=np.where(sel[:,None],Wd@g,0)
            Y+=g
    socket=near&(er>1.42)&(er<1.9)&~inside; Y=fill(Y,T,socket,A)
    Y=(Y+Y[m]*[-1,1,1])/2
    # the mouth shuts as the pawn's does, along the whole long line
    K=list(D['body_keys']); jo=-D['body_d'][K.index('Face_AK_jawOpen')][:,2]*100; mv=jo/jo[near].max(); lp=near&(ax<4)&(y<2.0)&(z<-4.5)&(z>-8.6); out_=~inside&(vis>.12); up_=np.where(lp&(mv<.12)&out_)[0]; lo_=np.where(lp&(mv>.3)&out_)[0]; dd,jj=cKDTree(V[up_]).query(V[lo_]); q=dd<.42; fixl=lo_[q]; seal=(fixl,up_[jj[q]])
    chin=-V[near&(ax<.3)&(y<1)&(vis>.4),2]; chin=chin[chin<12].max(); chin=min(chin,9.9 if sex=='CreatorFemale' else 11.3); low=near&(mv>.10)&(z<-5.2); tgt=np.zeros_like(V); tgt[fixl]=Y[up_[jj[q]]]+(V[fixl]-V[up_[jj[q]]])*.6-Y[fixl]; free=low.copy(); free[fixl]=False; free&=~(near&(z<-chin+.6)); Y=Y+fill(np.where(low[:,None],tgt,0),T,free,A,1)
    o_=np.argsort(np.abs(Y[fixl,0])); lx,ly,lz=np.abs(Y[fixl,0])[o_],Y[fixl,1][o_],Y[fixl,2][o_]; r=np.abs(Y[:,0]); dn=np.interp(r,lx,lz)-Y[:,2]; lim=np.interp(r,lx,ly)+np.maximum(dn-.25,0)*.85+.10
    f=near&out_&(mv>.2)&(r<2.6)&(dn>.2); g=np.where(f,np.maximum(lim-Y[:,1],0)*ss(2.6,1.6,r),0)   # the chin never stands out past the lip
    Y[:,1]+=np.where(f,.5*g+.5*(sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A@g),0)
    # the lower jaw: its skin is let loose between the lip and the throat, and laid on to the scan's
    lv=V[fixl]; o_=np.argsort(np.abs(lv[:,0])); lzV=np.interp(ax,np.abs(lv[o_,0]),lv[o_,2]); far=ss(2.2,4.5,ax); jw_=near&~inside&~earz&(z<lzV-.42-far*(.9 if sex=='CreatorFemale' else .55))&(z>-chin-1.6)&(y<8.6)&(z<(-5.3 if sex=='CreatorFemale' else -5.9))&(vis>.12)
    Y=fill(Y,T,jw_,A,1)
    for k in range(8):
        N=vnorm(Y,T); e_=np.where(jw_)[0]; d,j=tr.query(Y[e_],k=32); d=np.where((pn[j]*N[e_][:,None]).sum(2)>.2,d,99); b=d.argmin(1); r_=np.arange(len(e_)); j=j[r_,b]; d=d[r_,b]; g=np.zeros_like(Y); g[e_]=(p[j]-Y[e_])*(d<4.)[:,None]*ss(-chin-1.6,-chin+.2,z[e_])[:,None]
        for _ in range(5): g=np.where(jw_[:,None],Wd@g,0)
        Y=Y+g
    for _ in range(3): Y=np.where(jw_[:,None],.5*Y+.5*(Wd@Y),Y)
    ci=fixl[np.argmax(np.abs(Y[fixl,0]))]; cp=Y[ci]*[np.sign(Y[ci,0]),1,1]
    bag=near&(vis<.12)&(ax<5.2)&(y<8)&(z<-3.2)&(z>-10.5); Y=V+fill(Y-V,T,bag,A,1); Y[:,0]*=1-.20*bag*ss(.0,2.0,y+1.5)
    Y=(Y+Y[m]*[-1,1,1])/2
    # a stout neck that starts behind the jaws, a rising nape, loose skin under the throat
    r=np.abs(Y[:,0]); nk=ss(-7,-11,z)*ss(-24,-17,z)*ss(13,7,ax)*near; Y[:,0]+=V[:,0]*S['neck']*nk; Y[:,1]+=(V[:,1]-8)*S['neck']*nk*.7
    Y[:,1]+=S['nape']*np.exp(-((z+6.5)/5.5)**2)*ss(8.,13.,y)*np.exp(-(ax/6.)**4)*near; Y[:,1]-=S['dew']*np.exp(-((z+12.5)/3.5)**2)*ss(8.,4.5,y)*np.exp(-(ax/2.8)**2)*near; W=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
    wb=(near&~inside)*ss(-17,-12,z)*ss(2.,-5.,z)*ss(3.5,6.5,y)*ss(12.,9.,ax)*.6; wb=np.maximum(wb,(near&~inside)*ss(7.,10.,y)*ss(-15,-9,z)*ss(9.,4.,z)*.6)
    for _ in range(14): Y=Y+wb[:,None]*(W@Y-Y)
    if 'brow' in S:      # the shield over the eye stands out over it like a hood, from the snout's root to behind the eye
        e_=E(ec[None])[0]; r=np.abs(Y[:,0]); al=(Y[:,1]-e_[1])*.80-(r-e_[0])*.60; h_=Y[:,2]-(e_[2]+1.30-.16*al); g=near*~inside*np.exp(-(h_/.52)**2)*np.exp(-((al+.1)/2.3)**4)*ss(1.6,3.0,r)*(Y[:,1]<e_[1]+3.2)*S['brow']; Y=Y+g[:,None]*np.c_[np.sign(Y[:,0])*.62,np.full(len(Y),-.62),np.full(len(Y),-.10)]
    if 'brow' in S:      # under the jaw and behind the mouth's corner the skin runs over to the throat without a crease
        lz_=np.interp(np.abs(Y[:,0]),*(lambda o:(np.abs(Y[fixl,0])[o],Y[fixl,2][o]))(np.argsort(np.abs(Y[fixl,0])))); wj=near*~inside*(vis>.05)*ss(lz_-.7,lz_-1.9,Y[:,2])*ss(-19,-16,z)*ss(12.,9.,Y[:,1]); wj=np.maximum(wj,near*~inside*np.exp(-(((np.abs(Y[:,0])-cp[0]*1.02)/2.2)**2+((Y[:,1]-cp[1]-2.2)/1.5)**2+((Y[:,2]-cp[2]+1.4)/1.8)**2)))
        for _ in range(26): Y=Y+(wj*.6)[:,None]*(Wd@Y-Y)
    ye=eyes_of(D,c,E); B_=[]
    for s_ in(1,-1): R=1.525*.93*S['eye']; B_.append((E((ec*[1,0,1]+[0,ec[1]-1.164+1.525*.93*.86,0])[None])[0]*[s_,1,1],R))
    w_=near*~inside*ss(1.45,1.7,er)*ss(3.2,2.4,er)*(z<3)*.6
    for _ in range(4): Y=Y+w_[:,None]*(Wd@Y-Y)
    U=.08+.24*ss(1.25,1.6,er)
    for _ in range(3):
        for b,R in B_:
            v=Y-b; d=np.linalg.norm(v,axis=1); g=near&(vis>.10)&(d<R+U)&(d>1e-6); Y[g]=b+v[g]/d[g,None]*(R+U[g])[:,None]
    # the inside of the mouth keeps above the jaw's skin
    q=np.where(jw_)[0]; i=np.where((inside|(vis<.15))&near&(np.abs(Y[:,0])<6)&(Y[:,2]<lipz_(Y,fixl)+.2)&(Y[:,2]>-12))[0]; d,j=cKDTree(Y[q][:,:2]).query(Y[i][:,:2],k=6); fl=Y[q][j,2].max(1)+.30; Y[i,2]=np.where(d[:,0]<.8,np.maximum(Y[i,2],fl),Y[i,2])
    # what was the inside of the pawn's nose sinks out of sight, or it would show through the new nostrils
    deep=near&inside&(np.abs(Y[:,0])<2.6)&(y<2)&(z>-3.9+dz)&(z<-1+dz); Y[deep]+=[0,1.1,-.25]
    if 'soft' in S:      # corners run over into each other: broad smoothing that keeps the size (in and out by turns), not at the eyes and the lips' line
        lz_=np.interp(np.abs(Y[:,0]),*(lambda o:(np.abs(Y[fixl,0])[o],Y[fixl,2][o]))(np.argsort(np.abs(Y[fixl,0])))); keep_=ss(.12,.75,np.abs(Y[:,2]-lz_)+3*ss(cp[1]+.3,cp[1]+1.6,Y[:,1]))
        sm=near*~inside*(vis>.1)*ss(1.5,2.3,er)*ss(-19,-14,z)*ss(15.,12.,Y[:,1])*keep_; hold=Y.copy()
        for _ in range(S['soft']): Y=Y+(sm*.62)[:,None]*(Wd@Y-Y); Y=Y-(sm*.635)[:,None]*(Wd@Y-Y)
        Y=hold+np.clip(Y-hold,-.45,.45); Y=(Y+Y[m]*[-1,1,1])/2
        for b,R in B_:
            v=Y-b; d=np.linalg.norm(v,axis=1); g=near&(vis>.10)&(d<R+U)&(d>1e-6); Y[g]=b+v[g]/d[g,None]*(R+U[g])[:,None]
    # nostrils: two small oval pits high on the snout's sides
    tip=Y[(ax<.15)&(z<-1.5)&(z>-5)&near&~inside,1].min(); lipz=np.median(Y[fixl[np.abs(Y[fixl,0])<.6],2]); pn_=Y[(np.abs(np.abs(Y[:,0])-1.35)<.6)&near&out_&(Y[:,1]<tip+3.2)&(Y[:,2]>lipz+.7)]; nc=np.array([1.30*S['wide'],tip+1.15*S['muzzle'],0]); q=np.where(nose&(Y[:,0]>0)&(np.abs(Y[:,1]-nc[1])<.5))[0]; j=q[np.argmin(np.abs(Y[q,2]-(Y[(ax<.2)&near&~inside&(np.abs(Y[:,1]-nc[1])<.4)&(Y[:,2]>lipz),2].max()-.62*S['tall']))+np.abs(Y[q,1]-nc[1]))]; nc=Y[j].copy()
    # the front of the upper lip: let loose and drawn smooth, so no fold is left where the pawn's nose was
    sv=np.zeros(len(V),bool); sv[np.r_[seal]]=True; for_=near&~sv&(vis>.12)&(mv<.12)&(np.abs(Y[:,0])<1.9)&(Y[:,1]<tip+1.6)&(Y[:,2]>lipz-.3)&(Y[:,2]<nc[2]-.45); Y=fill(Y,T,for_,A)
    if 'brow' in S:      # the snout's side over the lip: the picture is torn there, so it is let loose and drawn smooth from the lip's row to the nostril and the eye
        r=np.abs(Y[:,0]); lz_=np.interp(r,*(lambda o:(np.abs(Y[fixl,0])[o],Y[fixl,2][o]))(np.argsort(np.abs(Y[fixl,0])))); hgt=Y[:,2]-lz_; e_=E(ec[None])[0]; sd=near&~sv&~inside&(mv<.12)&(Y[:,1]>tip+.35)&(Y[:,1]<e_[1]+.9)&(r>.55)&(hgt>.28)&(hgt<2.6)&(er>1.75); Y=fill(Y,T,sd,A); Y=(Y+Y[m]*[-1,1,1])/2
    nst=np.zeros(len(V)); N=vnorm(Y,T)
    for s_ in(1,-1): e_=(Y-nc*[s_,1,1])*[1,.72,1.15]; nst=np.maximum(nst,np.exp(-((e_**2).sum(1)/.27**2)**1.5)*near)
    rim=np.zeros(len(V))
    for s_ in(1,-1): rim=np.maximum(rim,np.exp(-((np.linalg.norm((Y-nc*[s_,1,1])*[1,.72,1.15],axis=1)-.42)/.16)**2)*near)
    Y=Y+N*(rim*.07-nst*.38)[:,None]
    return dict(vis=vis,Xfull=X,D=D,c=c,F=F,T=T,V=V,Y=Y,near=near,m=m,E=E,ec=ec,ins=inside,ye=ye,A=A,er=er,nz=nc[2],ny=tip,lipz=lipz,S=S,ear=earz,mv=mv,style=lambda q:q,corner=cp,seal=seal,nostril=nst,noseat=nc,balls=B_,Rz=Rz)
def lipz_(Y,k): return np.median(Y[k[np.abs(Y[k,0])<.6],2])
def eyes_of(D,c,E):
    eye=(D['eyes_co']-c)*100; s=np.sign(eye[:,:1]); o=s*0+1; return E(eye*np.c_[s,o,o])*np.c_[s,o,o]
def look(G,out,res=520,Y=None,w=30):
    "plain pictures: front, three-quarter, side, back"
    Y=G['Y'] if Y is None else Y; k=G['near'][G['T']].all(1); P=np.vstack([Y,G['ye']]); et=tri(faces(G['D'],'eyes')); t=np.vstack([G['T'][k],et+len(Y)]); C=np.r_[np.full((len(Y),3),.42),np.full((len(G['ye']),3),(.25,.12,.03))]
    return [qclay.shot(P,t,(0,2,-3),a,b,w,res,col=C) for a,b in((0,0),(38,8),(90,0),(150,15),(25,45),(30,-30))]
if __name__=='__main__':
    ims=[]
    for s in('CreatorFemale','CreatorMale'): G=design(s); ims+=look(G,s)
    qclay.sheet(ims,6 if 0 else 4,'liz.jpg')
