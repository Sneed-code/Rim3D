from fit3 import *
STY={ # how far each region goes from the pawn's own head (0) to the leopard's (1)
 'CreatorFemale':dict(muz=.88,corner=.72,brow=.90,jaw=.70,eye=1.33,emv=(.50,-.22,.02),tilt=-12,nose=.94,chin=.95,wide=.12,low=3.3,wideskull=.55,short=1.0,cheek=1.25,nape=2.3,neck=.20,stern=.2,mz=(1.24,1.24,1.08),occ=.30,pad=1.25,arch=.5),
 'CreatorMale':dict(muz=1.0,corner=.95,brow=1.0,jaw=1.0,eye=1.30,emv=(.55,-.12,.0),tilt=-11,nose=1.16,chin=1.0,wide=.28,low=3.6,wideskull=.8,short=.7,cheek=1.75,stern=.8,nape=2.9,neck=.32,mz=(1.36,1.42,1.20),occ=.38,pad=1.6,arch=.8)}
if KIN=='wolf': STY={
 'CreatorFemale':dict(muz=.97,corner=.76,brow=.88,jaw=.9,eye=1.28,emv=(.45,.38,.05),tilt=-13,nose=1.0,chin=.95,wide=.12,low=3.1,wideskull=.45,short=.6,cheek=1.0,nape=2.3,neck=.20,stern=.2,mz=(.98,.98,.94),occ=.28,pad=.7,arch=.6),
 'CreatorMale':dict(muz=1.0,corner=.95,brow=1.0,jaw=1.0,eye=1.22,emv=(.5,.35,.0),tilt=-13,nose=1.15,chin=1.0,wide=.25,low=3.5,wideskull=.7,short=.4,cheek=1.4,nape=2.9,neck=.32,stern=.8,mz=(1.12,1.18,1.18),occ=.38,pad=.9,arch=.9)}
if KIN=='fox': STY={
 'CreatorFemale':dict(muz=.95,corner=.76,brow=.88,jaw=.9,eye=1.34,emv=(.45,.30,.05),tilt=-15,nose=.86,chin=.95,wide=.14,low=2.6,wideskull=.35,short=.9,cheek=1.05,nape=2.2,neck=.16,stern=.1,mz=(.92,.92,.88),occ=.28,pad=.35,arch=.5),
 'CreatorMale':dict(muz=1.0,corner=.95,brow=1.0,jaw=1.0,eye=1.26,emv=(.5,.28,.0),tilt=-15,nose=1.0,chin=1.0,wide=.25,low=2.8,wideskull=.6,short=.7,cheek=1.35,nape=2.7,neck=.28,stern=.6,mz=(1.0,1.02,1.04),occ=.38,pad=.5,arch=.8)}
def fill(X,t,sel,A,order=2):
    "smooth skin over a patch, held by what lies round it"
    n=len(X); L,_=lap(n,t); M=(L.T@L if order==2 else -L).tocsr(); i=np.where(sel)[0]; o=np.where(~sel)[0]
    Y=X.copy(); Y[i]=sl.spsolve(M[i][:,i].tocsc(),-(M[i][:,o]@X[o])); return Y
def grow(sel,A,k=1):
    for _ in range(k): sel=sel|((A@sel.astype(float))>0)
    return sel
def design(sex,**over):
    S={**STY[sex],**over}
    D,c,F,T,V,X,near,m,E,ec,ins,idx=full(sex,tilt=S['tilt'],esc=S['eye'],emv=S['emv'])
    t=T[near[T].all(1)]; _,A=lap(len(V),T); inside=(np.load('vis_'+sex+'.npy')<.07)&near
    x,y,z=V.T; ax=np.abs(x); er=np.linalg.norm((np.c_[ax,y,z]-ec)*[1,.6,1.2],axis=1); lids=ss(2.3,1.3,er)
    U=X-V
    # how much of the animal, by place
    w=S['brow']*ss(-1.2,.2,z)+(1-ss(-1.2,.2,z))*(S['muz']*ss(2.8,1.6,ax)+S['corner']*(1-ss(2.8,1.6,ax)))
    lowjaw=ss(-6.4,-7.6,z); w=w*(1-lowjaw)+S['chin']*lowjaw
    w=w*(1-lids)+lids
    Y=V+U*w[:,None]
    # ears of our own go: the pawn's are drawn into the skull
    Yl=E(np.c_[ax,y,z])*np.c_[np.where(x<0,-1,1),np.ones((len(V),2))]; q=ss(1.42,1.22,er)[:,None]; Y=Y*(1-q)+Yl*q
    ear=near&(ax>5.2)&(y>4.4)&(y<11.8)&(z>-7.4)&(z<3.0)|near&(ax>3)&(y>5)&(y<10.3)&(z>-5.8)&(z<1.8)&(ax<5.3)&inside
    N=vnorm(V,T); 
    Y=fill(Y,T,ear,A,1)
    # the fold over the eye becomes one smooth slope from lid to brow
    up=near&(er>1.42)&(er<2.35)&~inside&(y<1.8); Y=fill(Y,T,up,A)
    brow=near&(z>1.7)&(z<6.2)&(y<4.5)&~inside&(er>2.0); Y=fill(Y,T,brow,A)
    r=np.abs(Y[:,0]); 
    side=np.sign(x); 
    def bump(cx,cy,cz,rx,ry,rz,d,sel=None):
        g=np.exp(-(((r-cx)/rx)**2+((Y[:,1]-cy)/ry)**2+((Y[:,2]-cz)/rz)**2)); g=g*(~inside)*near
        if sel is not None: g=g*sel
        Y[:]+=g[:,None]*np.c_[side*d[0],np.full(len(Y),d[1]),np.full(len(Y),d[2])]
    e2=E(ec[None])[0]
    notlid=1-ss(1.75,1.15,er)
    k=S['muz']
    bump(e2[0]-.9,e2[1]-1.5,e2[2]+1.0,1.0,2,.55,(0,-.30,-.18*S.get('stern',1)),notlid)      # inner brow low and forward
    bump(e2[0]+.9,e2[1]-.6,e2[2]+1.5,1.2,2,.6,(.05,-.22,.10),notlid)         # outer brow high
    lipz=np.median(Y[(ax<.1)&(z<-5.8)&(z>-6.1)&(y<-2),2])
    nz=np.median(Y[(ax<.1)&(np.abs(z+4.2)<.35)&(y<-2.4),2]); ny=np.median(Y[(ax<.1)&(np.abs(z+4.2)<.35)&(y<-2.4),1])
    # the mouth closes as the pawn's own does
    K=list(D['body_keys']); jo=-D['body_d'][K.index('Face_AK_jawOpen')][:,2]*100; mv=jo/jo[near].max()
    lp=near&(ax<4)&(y<2.0)&(z<-4.5)&(z>-8)
    out_=~inside&(np.load('vis_'+sex+'.npy')>.12); up_=np.where(lp&(mv<.12)&out_)[0]; lo_=np.where(lp&(mv>.3)&out_)[0]; dd,jj=cKDTree(V[up_]).query(V[lo_]); q=dd<.42; print('seal',q.sum(),np.abs(V[lo_[q],0]).max())
    low=near&(mv>.10)&(z<-5.2); fixl=lo_[q]; tgt=np.zeros_like(V); tgt[fixl]=Y[up_[jj[q]]]+(V[fixl]-V[up_[jj[q]]])-Y[fixl]
    free=low.copy(); free[fixl]=False; hold=~free
    dsp=np.where(low[:,None],tgt,0); fade=near&(z<-9.3); free&=~fade
    dsp=fill(dsp,T,free,A,1); Y=Y+dsp
    cr=np.array([np.abs(Y[fixl,0]).max()]); ci=fixl[np.argmax(np.abs(Y[fixl,0]))]; cp=Y[ci]*[np.sign(Y[ci,0]),1,1]
    dc=np.linalg.norm(np.c_[np.abs(Y[:,0]),Y[:,1:]]-cp,axis=1); hc=V[ci]*[np.sign(V[ci,0]),1,1]; hd=np.linalg.norm(np.c_[ax,y,z]-hc,axis=1)
    cor=near&(hd>.30)&(dc<3.0)&~inside&(ax>1.6)&(np.abs(V[:,2]-hc[2])<3)&(y<3); cor[fixl]=False; Y=fill(Y,T,cor,A)
    r=np.abs(Y[:,0]); G_=dict(corner=cp,seal=(fixl,up_[jj[q]]))
    # the inside of the mouth goes along with the lips and stays inside the narrower jaw
    bag=near&(np.load('vis_'+sex+'.npy')<.12)&(ax<5.2)&(y<8)&(z<-3.2)&(z>-10.5); Y=V+fill(Y-V,T,bag,A,1)
    deep=ss(0,2.2,np.linalg.norm(Y-Y[fixl].mean(0)*[0,1,1],axis=1)-0)*bag; Y[:,0]*=1-.22*bag*ss(.0,2.0,V[:,1]+1.5)
    # whisker pads and the cleft between them
    q_=S['pad']; bump(1.55,ny+.7,(nz+lipz)/2,.95,1.4,.75,(.22*q_,-.55*k*q_,-.04))
    # the bones under the coat: cheekbone from under the eye back to the ear, the hollow below it, the bridge of the nose, the chin
    h_=S['arch']; bump(e2[0]+1.7,e2[1]+1.4,e2[2]-1.7,1.5,2.4,.75,(.40*h_,-.22*h_,.05),notlid); bump(e2[0]+1.1,e2[1]+1.2,e2[2]-3.7,1.0,1.6,.8,(-.30*h_,.10*h_,0),notlid)
    bump(0,e2[1]-2.2,e2[2]-.9,.62,1.6,1.3,(0,-.30*h_,.06),notlid); bump(1.15,e2[1]-1.7,e2[2]-1.5,.42,1.2,.8,(-.10,.16*h_,0),notlid); bump(0,ny+1.6,lipz-1.7,.95,1.2,.8,(0,-.34*h_,-.14*h_))
    g=np.exp(-(r/.17)**2)*ss(nz+.1,nz-.25,Y[:,2])*ss(lipz-.35,lipz-.05,Y[:,2])*(Y[:,1]<ny+1.4)*(~inside)*near; Y[:,1]+=.34*g
    Y=(Y+Y[m]*[-1,1,1])/2
    ye=eyes_of(D,c,E)
    Kn=list(D['body_keys'])
    for q in('Face_AK_eyeWideLeft','Face_AK_eyeWideRight'): Y=Y+D['body_d'][Kn.index(q)]*100*S['wide']*S['eye']
    def style(p):
        p=np.array(p,float); q=p.copy(); a=np.abs(p[:,0]); sg=np.sign(p[:,0])
        # a deeper, broader muzzle, grown from its root under the eyes; less back to the skull
        wm=ss(2.2,-1.6,p[:,1])*ss(-1.9,-3.6,p[:,2])*ss(-11.5,-8.5,p[:,2])*ss(5.2,3.2,a) if KIN=='panther' else ss(3.2,-4.,p[:,1])*ss(-11.5,-8.5,p[:,2]); mx,mz_,my=S['mz']; q[:,0]+=wm*p[:,0]*(mx-1); q[:,2]+=wm*(p[:,2]+4.6)*(mz_-1); q[:,1]+=wm*(p[:,1]-2.2)*(my-1)
        q[:,1]-=S['occ']*np.maximum(p[:,1]-8.5,0)*ss(-9,-4,p[:,2]); q[:,2]-=2.0*ss(5.,13.,p[:,1])*ss(-2.,7.,p[:,2])*(1-np.clip(a/12,0,1)); q[:,1]-=1.5*ss(8,14,p[:,1])*ss(1,7,p[:,2])      # the back of the skull slopes into the neck
        # a lower, wider skull; a shorter face; broad cheeks
        q[:,2]-=S['low']*ss(1.5,9.5,p[:,2]); q[:,0]+=sg*S['wideskull']*ss(1.,4.,a)*np.exp(-((p[:,2]-4.)/3.2)**2)*ss(-2,2,p[:,1])*ss(13,8,p[:,1])
        q[:,2]+=S['short']*ss(-1,-9,p[:,2])*ss(-23,-11,p[:,2])
        q[:,0]+=sg*S['cheek']*ss(2.6,5.5,a)*np.exp(-((p[:,2]+3.4)/2.9)**2)*np.exp(-((p[:,1]-3.2)/3.6)**2)
        nk=ss(-9.5,-12,p[:,2])*ss(-26,-17,p[:,2])*ss(16,8,a);   # the neck alone: the shoulders at the same height stay
        q[:,0]+=p[:,0]*S['neck']*nk; q[:,1]+=(p[:,1]-8)*S['neck']*nk*.8
        q[:,1]+=S['nape']*1.25*np.exp(-((p[:,2]+7.5)/5.0)**2)*ss(8.,13.,p[:,1])*np.exp(-(a/6.)**4)
        return q
    nst=np.zeros(len(V))
    for sg in(1,-1):
        p0=Y[(np.abs(V[:,0]-sg*.9)<.35)&(np.abs(V[:,2]-V[np.argmin(np.where(near&(ax<.1)&(z<-1.5)&(z>-4),y,9)),2]+.55)<.4)&(y<-2)&~inside]
        if len(p0):
            c0=np.array([sg*.82*S['nose'],p0[:,1].min()+.05,p0[:,2].mean()]); dv=Y-c0; u=(dv[:,0]*sg*.75-dv[:,2]*.66); t_=(dv[:,0]*sg*.66+dv[:,2]*.75); g=np.exp(-(t_/.42)**2-((u-.25*t_**2)/.17)**2)*(np.abs(dv[:,1])<1.2)*near; nst=np.maximum(nst,g); Y[:,1]+=.30*g
    G_['nostril']=nst
    Y=style(Y); ye0=ye; ye=style(ye); cp=style(cp[None])[0]; G_['corner']=cp
    for sg in(1,-1):   # the eyeball stays a ball
        k=ye0[:,0]*sg>0; ye[k]=ye0[k]+(style(ye0[k].mean(0)[None])[0]-ye0[k].mean(0))
    # the back of the skull runs into the neck in one curve, without a ledge
    wb=(near&~inside&~ear)*ss(5.5,9.,y)*ss(-15,-9,z)*ss(9.,5.,z)*ss(8.5,6.,ax); W_=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
    for _ in range(12): Y=Y+.6*wb[:,None]*(W_@Y-Y)
    nz,lipz=style([[0,ny,nz],[0,ny,lipz]])[:,2]
    return dict(vis=np.load('vis_'+sex+'.npy'),Xfull=X,D=D,c=c,F=F,T=T,V=V,Y=Y,near=near,m=m,E=E,ec=ec,ins=inside,ye=ye,A=A,er=er,nz=nz,ny=ny,lipz=lipz,S=S,ear=ear,mv=mv,style=style,**G_)
if KIN in('lizard','snake'): from lizd import design,eyes_of      # its own way on to its scan
if __name__=='__main__':
    for sex,n in(('CreatorFemale','df'),('CreatorMale','dm')):
        G=design(sex); show(n,G['D'],G['F'],G['near'],G['Y'],G['ye'])
