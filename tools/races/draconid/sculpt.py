"""what the agama has not got: brow ridges running down to the nose, nostril swell, deep lower jaw, cheek line, the crown's rise. cm in the head's own space"""
from drad import *
def curve(P,n=60):
    from scipy.interpolate import CubicSpline
    P=np.array(P,float); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(P,axis=0),axis=1))]; return CubicSpline(s,P)(np.linspace(0,s[-1],n))
def ridge(Y,N,vis,P,r,h,up,ends=(1,1),flat=.35):
    "a swell along a line; r its half width, h its height, given one number or one for every mark"
    o=np.zeros_like(Y); C=curve(P); t=np.linspace(0,1,len(C)); tm=np.linspace(0,1,len(P)); H=np.interp(t,tm,np.broadcast_to(h,len(P)))*np.minimum(ss(0,.12,t) if ends[0] else 1,ss(1,.88,t) if ends[1] else 1); R=np.interp(t,tm,np.broadcast_to(r,len(P))); y=Y*np.c_[np.where(Y[:,0]<0,-1,1),np.ones((len(Y),2))]; d,j=cKDTree(C).query(y); g=np.exp(-np.abs(d/R[j])**1.7)*H[j]; u=np.array(up,float); u/=np.linalg.norm(u); s=np.c_[np.where(Y[:,0]<0,-1,1)*u[0],np.full(len(Y),u[1]),np.full(len(Y),u[2])]; return (s*(1-flat)+N*flat)*(g*vis)[:,None]
TO2=[(0,-12,-5.6),(0,-11.2,-3.5),(0,-8,-2.),(0,-4.6,1.),(0,-2.4,3.6),(0,1,5.6),(0,5,7.6),(0,9.5,8.6),(0,13.5,7.8),(0,16.5,5),None,None,(0,-11.,-9.3),(0,-10,-11.1),(0,-8,-11.9),(0,-3.5,-11.2),(0,2.5,-10.3),None,None,None,
 (3.4,-10.3,-6.2),(2.1,-11.6,-5.8),(2.7,-9.6,-3.7),(4.7,-5.6,-5.2),(4.0,-7.4,-10.2),(2.4,-4.3,1.3),(5.4,-2.6,2.5),(7.3,.3,3.3),None,(8.2,3.4,-1.6),(7.7,4.8,-5.6),(8.2,5,4.6),(10,9,-3),(5.4,5,-9.2),(7,14,4.2)]
LIP=[(0,-11.5,-8.2),(3.1,-10.5,-8.25),(4.5,-6.6,-7.5),(5.2,-2,-6.2),(5.6,2.,-4.3)]
def lips(G,mi):
    "the rows of points where the upper and the lower lip meet, from the middle to the corner"
    lo,up=G['seal']; Y=G['Y']; V=G['V']; A=G['A'].tocoo(); M=sp.csr_matrix((np.linalg.norm(V[A.row]-V[A.col],axis=1),(A.row,A.col)),A.shape); c=mi[[tuple(p[1]) for p in PAIRS].index((5.3,2.0,-3.6))]; c=c if V[c,0]>0 else G['m'][c]; R=[]
    for row in(up,lo):
        s=row[np.argmin(np.abs(Y[row,0]))]; pr=sp.csgraph.dijkstra(M,indices=s,return_predecessors=True)[1]; P=[c]
        while P[-1]!=s: P.append(pr[P[-1]])
        R.append(np.array(P[::-1]))
    return R
def measure(G,sex):
    "a second smooth pull, by the same marked points of the pawn's own face, brought to the sheet's numbers; the lips' line becomes its smile, the eyes stay"
    f=sex=='CreatorFemale'; Y=G['Y']; V=G['V']; mi=marks(sex,G['D'],V); m=np.array([-1,1,1]); W=np.array([.90,.97,.95] if f else [1.,1,1]); a=[];b=[]
    sc=np.array([q[1] for q in PAIRS],float)
    for (fr,_),t in zip(TO,TO2):
        if t is None or fr in((1.8,-4.4,-3.9),): continue
        d_=np.linalg.norm(sc-np.array(fr),axis=1); i=mi[d_.argmin()]
        if d_.min()>.02: continue
        t=np.array(t,float)*W; p=Y[i].copy()
        if t[0]==0: p[0]=0; a.append(p); b.append(t)
        else: p[0]=abs(p[0]); a+=[p,p*m]; b+=[t,t*m]
    L=curve(np.array(LIP)*W,200); up,lo=lips(G,mi)
    for row in(up,lo):
        q=Y[row]; s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(q,axis=0),axis=1))]; s/=s[-1]
        for j in range(0,len(row),1):
            p=q[j].copy(); e=L[int(round(s[j]*199))].copy(); u=Y[up][np.argmin(np.linalg.norm(Y[up]-p,axis=1))]; e[2]-=min(max(u[2]-p[2],0.),.2)
            if j==0: p[0]=e[0]=0; a.append(p); b.append(e)
            else: a+=[p,p*m]; b+=[e,e*m]
    e=G['E'](G['ec'][None])[0]
    for d in np.vstack([np.eye(3)*1.6,-np.eye(3)*1.6]): a+=[e+d,(e+d)*m]; b+=[e+d,(e+d)*m]
    i=np.where((V[:,2]<-17)&(V[:,2]>-26)&(np.abs(V[:,0])<12))[0][::11]; a+=list(Y[i]); b+=list(Y[i]); a,b=np.array(a),np.array(b); u=np.unique(a.round(4),axis=0,return_index=True)[1]; a,b=a[u],b[u]
    F_=tps(a,b,-.3); n=F_(Y[G['near']]); w=ss(-18,-13,V[G['near'],2])[:,None]; Y=Y.copy(); Y[G['near']]+=w*(n-Y[G['near']]); G=dict(G); G['noseat']=F_(G['noseat'][None])[0]; G['corner']=F_(G['corner'][None])[0]; G['Y']=(Y+Y[G['m']]*[-1,1,1])/2; G['rows']=(up,lo); return G
def lay_lips(G,sex):
    "the lips laid anew along the sheet's mouth line: every point by how far along the pawn's own mouth it is, how high over the line and how far in"
    Y=G['Y'].copy(); V=G['V']; W=np.array([.90,.97,.95] if sex=='CreatorFemale' else [1.,1,1]); up=G['rows'][0]; c0=V[up]*[0,1,1]+np.abs(V[up])*[1,0,0]; s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(c0,axis=0),axis=1))]; from scipy.interpolate import PchipInterpolator as PC; c=PC(s/s[-1],c0)(np.linspace(0,1,200)); L=curve(np.array(LIP)*W,200)
    def inn(q): t=np.gradient(q,axis=0)*[1,1,0]; t=unit_(t); return np.c_[-t[:,1],t[:,0],t[:,0]*0]
    nv,nl=inn(c),inn(L); i=np.where(G['near']&(np.abs(V[:,0])<3.6)&(V[:,1]<2)&(V[:,2]-c[0,2]<2.6)&(V[:,2]-c[0,2]>-4.5))[0]; q=np.c_[np.abs(V[i,0]),V[i,1:]]; j=np.linalg.norm(q[:,None,:2]-c[None,:,:2],axis=2).argmin(1); e=q-c[j]; o=(e*nv[j]).sum(1); h=e[:,2]; past=np.linalg.norm(e[:,:2],axis=1)-np.abs(o)
    out=(G['vis'][i]>.08)|(o<.02); ch=(3.1 if sex=='CreatorMale' else 2.45); dn=np.clip(-h/ch,0,1.5); u_=j/199.; w=np.where(out,np.where(h>0,ss(1.35,.75,h),ss(1.22,.92,dn)),ss(1.5,.8,np.abs(h))*ss(1.5,.8,o))*ss(1.0,.25,past); op=np.where(o<0,o*.55,o*1.2); low=h<0; op=np.where(low&out,o*.35+dn**2*(1.5-.4*u_),op); hz=np.where(low&out,h*(3.25/ch)*W[2]*(1+.55*u_**2),h*1.25); p=L[j]+nl[j]*op[:,None]+np.array([0,0,1.])*hz[:,None]; p[:,0]*=np.where(V[i,0]<0,-1,1); p[np.abs(V[i,0])<1e-3,0]=0
    Y[i]=Y[i]*(1-w[:,None])+p*w[:,None]; sel=np.zeros(len(V),bool); sel[i[out&(h>.55)&(h<1.9)&(past<1.)]]=True; sel[i[out&(dn>.95)&(past<2.)]]=True; zc=c[0,2]-ch; sel|=G['near']&~G['ins']&(np.abs(V[:,0])<5.2)&(V[:,2]<zc+1.2)&(V[:,2]>zc-1.6)&(V[:,1]<5.)&(np.abs(V[:,0])<5.2)&(Y[:,1]>-30); sel[i[out&(dn<.92)&(past<.6)]]&=(h[out&(dn<.92)&(past<.6)]>.55); sel[i[out&(h<.3)&(dn<1.3)&(past>.12)&(past<2.2)]]=True; G['lip']=np.zeros(len(V)); G['lip'][i]=w*out
    Y=fill(Y,G['T'],sel,G['A'],2); return (Y+Y[G['m']]*[-1,1,1])/2
unit_=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)
def sculpt(G,sex):
    G=measure(G,sex)
    Y0=lay_lips(G,sex)
    G['Y']=Y0
    f=sex=='CreatorFemale'; Y=G['Y'].copy(); T=G['T']; A=G['A']; Wd=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A; near=G['near']; ins=G['ins']; vis=ss(.05,.14,G['vis'])*near*~ins; er=G['er']; eye=ss(1.25,1.75,er); k=.78 if f else 1.; X=.93 if f else 1.
    lo,up=G['seal']; lz=lambda r:np.interp(r,*(lambda o:(np.abs(Y[up,0])[o],Y[up,2][o]))(np.argsort(np.abs(Y[up,0]))))
    N=vnorm(Y,T); D=np.zeros_like(Y); e=G['E'](G['ec'][None])[0]
    D+=ridge(Y,N,vis*ss(1.0,1.5,er),[(1.15*X,-7.2,-.9),(2.5*X,-4.4,.9),(e[0]-.8,-2.7,1.75),(e[0]+1.3,-1.4,2.3),(e[0]+2.9,1.3,2.9),(e[0]+3.4,5.5,3.6),(e[0]+3.0,9,5.0)],[.8,.95,1.05,1.1,1.1,1.3,1.5],np.array([.5,1.2,1.7,1.7,1.3,.9,.5])*k,(.25,-.62,.55))
    D+=ridge(Y,N,vis,[(0,-9.5,-2.9),(0,-6,-.6),(0,-3,2.2),(0,1,4.7),(0,6,6.8)],[.5,.5,.55,.7,.9],np.array([.1,.35,.7,.95,1.0])*k,(0,-.4,.9))
    D+=ridge(Y,N,vis,[(1.0*X,-5.2,.3),(1.9*X,-2.9,2.5),(2.9*X,.2,4.3),(3.9*X,4.,5.9),(4.5*X,8.,6.6)],[.4,.45,.5,.6,.7],np.array([.2,.6,.85,.9,.8])*k,(.1,-.4,.9))      # the ribs the crest's side rows stand on
    D+=ridge(Y,N,vis,[(e[0]-2.3,-2.6,-1.6),(e[0]-.2,-1.9,-2.6),(e[0]+2.,0.4,-2.5),(e[0]+3.3,3.2,-2.9)],[.55,.6,.7,.8],.5*k,(.6,-.3,-.2),flat=.6)      # the cheek bone under the eye
    D+=ridge(Y,N,vis,[(e[0]+2.6,2.8,-6.4),(e[0]+3.6,5.2,-5.2),(e[0]+3.9,7.2,-2.6)],[1.5,1.7,1.6],(.3 if f else .6),(.9,.1,-.3),flat=.3)     # the jaw's muscle
    nc=np.array([1.95*X,-10.6*(.97 if f else 1),-4.4*(.95 if f else 1)]); q=np.where(near&~ins&(Y[:,0]>0))[0]; nc=Y[q[np.linalg.norm(Y[q]-nc,axis=1).argmin()]].copy(); G['noseat']=nc
    D+=ridge(Y,N,vis,[nc+[-.5,-.6,.5],nc+[.1,.2,1.0],nc+[.7,1.3,.6]],[.75,.85,.8],np.array([.35,.75,.4])*k,(.35,-.35,.8),flat=.3)
    for s_ in(1,-1):
        v=Y-G['E'](G['ec'][None])[0]*[s_,1,1]; D-=(N*(np.exp(-((np.linalg.norm(v*[1,.7,1.1],axis=1)-2.5)/.6)**2)*(v[:,2]<1.2)*.04*vis)[:,None])   # the eye lies in a hollow
    for _ in range(3): D=.5*D+.5*(Wd@D)
    Y=Y+D*(.35+.65*eye)[:,None]
    def balls(Y):
        for b,R in G['balls']:
            v=Y-b; d=np.linalg.norm(v,axis=1); U=.08+.16*ss(1.25,1.6,er); q=near&(G['vis']>.10)&(d<R+U)&(d>1e-6); Y[q]=b+v[q]/d[q,None]*(R+U[q])[:,None]
        return Y
    wr=near*~ins*ss(1.10,1.34,er)*ss(4.2,2.8,er)*.85      # lids run over into brow and cheek, no stack of folds at the outer corner
    for i in range(60): Y=Y+wr[:,None]*(Wd@Y-Y)
    for _ in range(3):      # where the ball stands higher than the face, the face rises round it in one soft mound
        need=np.zeros(len(Y)); N_=vnorm(Y,T)
        for b,R in G['balls']: v=Y-b; d=np.linalg.norm(v,axis=1); q=near&(G['vis']>.05)&(er>1.02)&(d<R+.30)&((v*N_).sum(1)>-.3*R); need[q]=np.maximum(need[q],(R+.30-d[q]))
        m_=near&~ins&(er>1.0)
        for _ in range(34): need=np.maximum(need*.985,(Wd@need)*m_)
        Y=Y+N_*need[:,None]
        for _ in range(4): Y=Y+.5*wr[:,None]*(Wd@Y-Y)
    Y=balls(Y)
    # a wedge from the front: cheeks draw in towards the chin, the crown stands up between the horns
    z_=Y[:,2]; out=near*ss(-22,-16,G['V'][:,2]); tp=(.20 if f else .17)*ss(-2.2,-9.5,z_)*ss(9,2,Y[:,1])*ss(-9.5,-4,Y[:,1])*out; Y[:,0]*=1-tp
    Y[:,2]+=(1.0 if f else 1.5)*np.clip(1-(Y[:,0]/6.5)**2,0,1)*ss(0,6,Y[:,1])*ss(17,11,Y[:,1])*ss(3,6.5,z_)*out
    # the back of the skull runs over into the neck
    z=Y[:,2]; w=near*~ins*ss(4.5,8.5,Y[:,1])*ss(-22,-16,G['V'][:,2])*.6
    for _ in range(70): Y=Y+w[:,None]*(Wd@Y-Y)
    Y=balls(Y)
    for b,R in G['balls']:      # the pocket behind the lids stays inside the eyeball
        v=Y-b; d=np.linalg.norm(v,axis=1); q=near&ins&(G['vis']<.04)&(er<2.6)&(d<R+2.5)&(d>R-.08); Y[q]=b+v[q]/d[q,None]*(R-.08)
    N=vnorm(Y,T); nst=np.zeros(len(Y))
    for s_ in(1,-1):
        e_=(Y-(G['noseat']+[.05,-.1,.15])*[s_,1,1])*[1,.75,1.2]; d=np.linalg.norm(e_,axis=1); g=near*~ins; p=np.exp(-(d/.62)**4)*g; nst=np.maximum(nst,p); Y=Y-N*(p*.95)[:,None]+N*(np.exp(-((d-.95)/.28)**2)*.2*g)[:,None]
    yl=np.interp(Y[:,1],[-11.5,-10.5,-6.6,-2,2.],[-8.2,-8.25,-7.5,-6.2,-4.3]); dz=Y[:,2]-yl; w_=near*ss(1.5,-7.5,Y[:,1])*ss(-22,-16,G['V'][:,2]); up_=ss(.5,1.6,dz); dn_=ss(.6,1.8,-dz)      # a finer muzzle: lower towards the nose, a shallower chin; the line of the lips stays
    Y=Y.copy(); Y[:,2]-=w_*(up_*(dz-.5)*(.20 if f else .17)+dn_*(dz+.6)*.22); Y[:,0]*=1-w_*ss(1.2,3.5,dz)*.10
    G=dict(G); G['nostril']=nst; G['Y']=(Y+Y[G['m']]*[-1,1,1])/2; return G
SHEET={'CreatorMale':(.286,(287,66),(601,63)),'CreatorFemale':(.32,(291,570),(603,570))}
REF=np.asarray(Image.open('/mnt/user-data/uploads/8b45dbbc-image.png')) if 0 else None
def compare(G,sex,out,w=34.,res=600,col=None,extra=None):
    import cv2; from PIL import Image; R=np.asarray(Image.open('/mnt/user-data/uploads/8b45dbbc-image.png')); k,fr,sd=SHEET[sex]; c=np.array([0,2,-2.]); I=[]
    def crop(x,y): 
        n=w/k/2; M=np.array([[res/(2*n),0,-(x-n)*res/(2*n)],[0,res/(2*n),-(y-n)*res/(2*n)]]); q=cv2.warpAffine(R,M,(res,res),flags=cv2.INTER_CUBIC); return np.where(q[...,3:]>128,q[...,:3],90).astype('u1')
    K=G['near'][G['T']].all(1); P=np.vstack([G['Y'],G['ye']]); et=tri(faces(G['D'],'eyes')); t=np.vstack([G['T'][K],et+len(G['Y'])]); C=np.r_[np.full((len(G['Y']),3),.36),np.full((len(G['ye']),3),(.35,.2,.03))]
    if extra is not None: t=np.vstack([t,extra[1]+len(P)]); P=np.vstack([P,extra[0]]); C=np.vstack([C,extra[2]])
    s=lambda a,b:qclay.shot(P,t,c,a,b,w,res,col=C)
    I=[crop(fr[0],fr[1]-c[2]/k),s(0,0),s(90,0),s(38,10)]; qclay.sheet(I,4,out)
if __name__=='__main__':
    import sys
    for s in sys.argv[1:]: compare(sculpt(design(s),s),s,f'scu_{s}.jpg')
