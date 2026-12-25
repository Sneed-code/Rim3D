"""The other lizard-kin face, close to a person's (docs/design/kin.md, "Two faces"): the pawn's own head, reshaped by rule: big eyes set wide,
a low flat nose with open nostrils, a small chin, heavy brows, a broad crown, no ears. Gives the same record as lizd.py's design()."""
import sys
from lizd import *
STY={'CreatorFemale':dict(muzzle=1.,wide=1.,tall=1.,eye=1.36,emv=(.50,-.10,.10),yaw=9,neck=.02,nape=.4,dew=0.,jaw=0.,open=.42),
     'CreatorMale':dict(muzzle=1.,wide=1.08,tall=1.,eye=1.22,emv=(.42,-.05,.10),yaw=9,neck=.22,nape=1.6,dew=.3,jaw=.3,open=.45)}
# spots on the pawn's head (woman's, cm from between the eyes) and where they go
PAIRS=[((0,-2.55,.3),(0,-2.4,.35)),((0,-3.1,-1.1),(0,-2.85,-.85)),((0,-4.12,-2.45),(0,-3.75,-1.9)),((0,-4.05,-3.0),(0,-3.9,-2.6)),((0,-3.35,-3.75),(0,-3.8,-3.5)),((0,-2.45,2),(0,-2.6,2.1)),((0,-2.05,4),(0,-2.35,4.5)),((0,0,8.),(0,-.3,8.2)),((0,5,10.2),(0,5.2,10.1)),((0,12,8.8),(0,12,8.6)),((0,15.6,4.),(0,14.6,3.6)),
((0,-2.85,-4.2),(0,-3.2,-4.3)),((0,-3.05,-5.2),(0,-3.35,-5.35)),((0,-2.4,-6.7),(0,-2.75,-6.95)),((0,-1.85,-7.5),(0,-2.0,-7.8)),((0,-1.85,-8.3),(0,-1.9,-8.5)),((0,-.8,-9.8),(0,-.4,-9.6)),((0,2,-9.8),(0,2.4,-9.4)),
((2.25,-1.4,-6.1),(2.15,-1.75,-6.2)),((1.6,-2.2,-4.9),(1.7,-2.45,-5.0)),((1.2,-1.9,-7.6),(.95,-2.0,-7.7)),((1.0,-2.4,1.0),(1.35,-2.5,1.1)),((2.9,-1.9,1.75),(3.4,-2.35,2.45)),((4.6,-.9,1.4),(5.8,-1.1,2.8)),
((5.3,.5,-2.0),(6.65,.0,-1.7)),((5.0,1.3,-5.0),(4.9,1.0,-4.7)),((5.8,3.,3.),(6.7,3.2,3.4)),((5.6,5.2,-6.3),(5.2,5.4,-5.9)),((3.6,3.,-9.4),(2.7,3.2,-8.8)),((5.,13.,2.),(5.4,12.4,2.2)),
# the nostrils turn from under the nose to its front: their front, back, outer and inner edge and their floor; the wings round them
((.75,-3.38,-3.40),(1.50,-3.60,-2.35)),((1.0,-2.33,-3.75),(1.10,-3.35,-3.85)),((1.27,-2.85,-3.45),(2.0,-3.0,-3.05)),((.48,-2.95,-3.68),(.78,-3.65,-3.2)),((.8,-2.9,-3.23),(1.34,-2.35,-3.05)),
((1.3,-2.75,-2.6),(2.05,-2.75,-1.8)),((1.6,-2.0,-3.4),(2.65,-2.25,-3.2)),((1.5,-1.75,-4.0),(2.2,-2.5,-4.2)),((.7,-3.75,-2.7),(.95,-3.65,-1.9))]
def design(sex,**over):
    S={**STY[sex],**over}; D,c,F,V=load(sex); T=tri(F); _,A=lap(len(V),T); w=sex=='CreatorFemale'; m=cKDTree(V).query(V*[-1,1,1])[1]; vis=np.load('vis_'+sex+'.npy'); x,y,z=V.T; ax=np.abs(x); near=(z>-24)&(ax<13); inside=(vis<.07)&near; mir=np.array([-1,1,1])
    Df,_,_,Vf=(D,None,None,V) if w else load('CreatorFemale'); o=np.where(np.load('vis_CreatorFemale.npy')>.15)[0]; mi=o[cKDTree(Vf[o]).query([q[0] for q in PAIRS])[1]]; was=Vf[mi]
    if not w: h=np.where(V[:,2]>-13)[0]; mi=h[cKDTree(vuv(D)[h]).query(vuv(Df)[mi])[1]]
    src=V[mi].copy(); mid=np.array([q[0][0]<1e-6 for q in PAIRS]); src[mid,0]=0; src[~mid,0]=np.abs(src[~mid,0]); was=was*np.c_[np.where(mid,0,np.sign(was[:,0])),np.ones((len(was),2))]; dst=src+(np.array([q[1] for q in PAIRS])-np.array([q[0] for q in PAIRS]))
    Kb=list(D['body_keys']); key=lambda k:D['body_d'][Kb.index('Face_AK_'+k)]*100.; wide_=(key('eyeWideLeft')+key('eyeWideRight'))*S['open']
    ec=(D['eyes_co']-c)*100; ec=ec[ec[:,0]>0]; ec=(ec.min(0)+ec.max(0))/2; a=np.radians(S['yaw']); Rz=np.array([[np.cos(a),-np.sin(a),0],[np.sin(a),np.cos(a),0],[0,0,1.]]); E=lambda q:(q-ec)@Rz.T*S['eye']+ec+np.array(S['emv'])
    ring=np.vstack([ec+[r*np.cos(b),d,.85*r*np.sin(b)] for b in np.linspace(0,2*np.pi,12,endpoint=False) for r,d in((1.0,-.9),(1.55,-.5))]+[ec,ec+[0,1,0]]); fix=V[(z<-15)&(z>-24)&(ax<12)][::9]; o=~mid
    a_=np.vstack([src,src[o]*mir,ring,ring*mir,fix]); b_=np.vstack([dst,dst[o]*mir,E(ring),E(ring)*mir,fix]); a_,u=np.unique(a_.round(5),axis=0,return_index=True); b_=b_[u]
    Y=V.copy(); f=tps(a_,b_,2e-2); Y[near]=f(V[near]); fa=ss(-22,-15,z)[:,None]; Y=V*(1-fa)+Y*fa; X=Y.copy(); er=np.linalg.norm((np.c_[ax,y,z]-ec)*[1,.6,1.2],axis=1)
    side=np.where(x<0,-1.,1.); Vl=(V+wide_)*np.c_[side,np.ones((len(V),2))]; Yl=E(Vl)*np.c_[side,np.ones((len(V),2))]; q=ss(1.75,1.2,er)[:,None]; Y=Y*(1-q)+Yl*q
    Wd=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A; dz=0 if w else -.95
    # ears and nose: let loose and closed over
    earz=(ax>5.4)&(y>4.4)&(y<12.5)&(z>-7.8)&(z<3.2)&near|near&(ax>3)&(y>5)&(y<11.)&(z>-5.8)&(z<1.8)&(vis<.2)
    nose=near&(ax<2.6)&(y<-1.2)&(z<.2+dz)&(z>-4.9+dz)&(vis>.74)
    Y=fill(Y,T,earz,A,1); e_=earz.copy()
    for _ in range(3): e_=grow(e_,A,1); Y=np.where((e_&~inside)[:,None],.3*Y+.7*(Wd@Y),Y)
    for _ in range(4): Y=np.where(nose[:,None],.5*Y+.5*(Wd@Y),Y)
    r=np.abs(Y[:,0]); sg=np.sign(Y[:,0]); out_=~inside&near; e2=E(ec[None])[0]; sc=1. if w else 1.12
    def bump(cx,cz,rx,rz,d,tilt=0.,sel=1.,p=1.):
        "swells the face at one spot seen from the front (both sides)"
        nonlocal Y,r
        u=(r-cx)*np.cos(tilt)+(Y[:,2]-cz)*np.sin(tilt); v=-(r-cx)*np.sin(tilt)+(Y[:,2]-cz)*np.cos(tilt); g=np.exp(-((u/rx)**2+(v/rz)**2)**p)*out_*(Y[:,1]<5)*sel; Y=Y+g[:,None]*np.c_[sg*d[0],np.full(len(Y),d[1]),np.full(len(Y),d[2])]; r=np.abs(Y[:,0])
    lid=1-ss(1.75,1.35,er); nz=-3.15+dz
    # a low broad muzzle: a flat bridge from between the eyes to a wide, blunt nose
    bump(0,-1.2+dz,1.45,1.8,(0,-.30*sc,0)); bump(0,nz-1.5,2.1,.8,(0,-.15,0))
    # heavy brows: a ridge from the nose's root, over the eye and down its outer side; cheekbones
    for t in np.linspace(0,1,9):
        an=np.radians(158-(158+12)*t); R_=1.95*S['eye']; bump(e2[0]+R_*1.02*np.cos(an),e2[2]+.25+R_*.80*np.sin(an),.62,.36,(0,-.46-.24*np.sin(np.pi*t),.10*np.sin(np.pi*t)) if w else (0,-.26-.12*np.sin(np.pi*t),.10),tilt=an+np.pi/2,sel=lid)
    bump(4.6,-2.9,1.5,1.1,(.18,-.30,0),tilt=.5,sel=lid); bump(3.3,-5.0,1.2,1.3,(-.10,.22,0),sel=lid)
    # fuller lips
    lz=-6.05+dz*1.2; bump(0,lz+.45,1.45,.36,(0,-.10,.03)); bump(0,lz-.62,1.30,.42,(0,-.26,-.04))
    for t in np.linspace(0,2*np.pi,14,endpoint=False):      # a raised rim round each nostril
        bump(1.34*sc+.78*np.cos(t)*.95,nz+.05+.88*np.sin(t),.28,.28,(0,-.06,0))
    Y=(Y+Y[m]*mir)/2
    lp=near&(ax<4)&(y<2.0)&(z<-4.5)&(z>-8.6); jo=-key('jawOpen')[:,2]; mv=jo/jo[near].max(); o2=~inside&(vis>.12); up_=np.where(lp&(mv<.12)&o2)[0]; lo_=np.where(lp&(mv>.3)&o2)[0]; dd,jj=cKDTree(V[up_]).query(V[lo_]); q=dd<.42; fixl=lo_[q]; seal=(fixl,up_[jj[q]])
    ci=fixl[np.argmax(np.abs(Y[fixl,0]))]; cp=Y[ci]*[np.sign(Y[ci,0]),1,1]
    r=np.abs(Y[:,0]); nk=ss(-9,-13,z)*ss(-24,-17,z)*ss(13,7,ax)*near; Y[:,0]+=V[:,0]*S['neck']*nk; Y[:,1]+=(V[:,1]-8)*S['neck']*nk*.7; Y[:,1]+=S['nape']*np.exp(-((z+6.5)/5.5)**2)*ss(8.,13.,y)*np.exp(-(ax/6.)**4)*near
    wb=(near&~inside)*np.maximum(ss(5.,8.,y)*ss(-13,-9,z)*ss(9.,4.,z)*.5,earz*.6)
    for _ in range(10): Y=Y+wb[:,None]*(Wd@Y-Y)
    ye=eyes_of(D,c,E); B_=[]
    for s_ in(1,-1): R=1.525*.93*S['eye']; B_.append((E((ec*[1,0,1]+[0,ec[1]-1.164+1.525*.93*.86,0])[None])[0]*[s_,1,1],R))
    U=.07+.20*ss(1.25,1.7,er)
    for _ in range(3):
        for b,R in B_:
            v=Y-b; d=np.linalg.norm(v,axis=1); g=near&(vis>.10)&(d<R+U)&(d>1e-6); Y[g]=b+v[g]/d[g,None]*(R+U[g])[:,None]
    Y=close(Y,V,ec,Rz,B_,er,near,vis)
    tip=Y[(ax<.5)&(np.abs(Y[:,2]-nz)<.8)&near&~inside,1].min(); lipz=np.median(Y[fixl[np.abs(Y[fixl,0])<.6],2]); hole=near&(np.abs(ax-.85)<.32)&(y<-2.3)&(z<-3.1+dz)&(z>-3.75+dz)&(vis<.62); nc=np.r_[ax[hole]*0+np.abs(Y[hole,0]),Y[hole,1],Y[hole,2]].reshape(3,-1).mean(1); nst=hole*1.
    return dict(vis=vis,Xfull=X,D=D,c=c,F=F,T=T,V=V,Y=Y,near=near,m=m,E=E,ec=ec,ins=inside,ye=ye,A=A,er=er,nz=nc[2],ny=tip,lipz=lipz,S=S,ear=earz,mv=mv,style=lambda q:q,corner=cp,seal=seal,nostril=nst,noseat=nc,balls=B_,Rz=Rz,human=True)
def close(Y,V,ec,Rz,balls,er,near,vis,gap=.075):
    "the lids' edge lies on the eyeball all the way into both corners: no slit between them"
    Y=Y.copy()
    for sg,(m,R) in zip((1,-1),balls):
        Q=Rz if sg>0 else np.diag([-1.,1,1])@Rz@np.diag([-1.,1,1]); r=np.array([R,R*.86,R]); p=((Y-m)@Q)/r; rho=np.linalg.norm(p,axis=1); lim=1+gap/R; w=ss(1.32,1.02,er)*near*(vis>.03)*(V[:,0]*sg>0)*(rho>lim); to=m+(p/np.maximum(rho,1e-6)[:,None]*lim*r)@Q.T; Y+=w[:,None]*(to-Y)
    return Y
if __name__=='__main__':
    ims=[]
    for s in(sys.argv[1:] or ['CreatorFemale']):
        G=design(s); Y=G['Y']; k=G['near'][G['T']].all(1); P=np.vstack([Y,G['ye']]); t=np.vstack([G['T'][k],tri(faces(G['D'],'eyes'))+len(Y)]); C=np.r_[np.full((len(Y),3),.42),np.full((len(G['ye']),3),(.25,.12,.03))]
        ims+=[qclay.shot(P,t,(0,2,-1.5),a,b,w,640,col=C) for a,b,w in((0,0,24),(38,4,24),(90,0,28))]+[qclay.shot(P,t,(0,0,-3),0,0,10,640,col=C)]
    qclay.sheet(ims,4,'z.jpg')
