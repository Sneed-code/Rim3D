"hair of the women: braids laid along lines on the skull, cropped locks, curls and a sweep. SEX=f python3 hairf.py f0"
import sys,numpy as np,lab as L,ref,faces as F,hair as R
from scipy.spatial import cKDTree
unit=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)
HL=np.array([(0,15),(9,18),(24,15),(44,9),(60,-3),(72,-17),(82,-14),(92,3),(105,-4),(125,-22),(150,-36),(180,-42)],float).T
class Skull(R.Skin):
    def __init__(o,n,deep=900):
        R.Skin.__init__(o,n); f=o.f; o.c=np.array([0,f.y(f.h['root']+10),f.z(f.h['eye']-22)]); v=np.nonzero((o.q[:,2]>f.z(deep))&(np.abs(o.q[:,0])<.26)&~R.h.EARS)[0]; o.tree=cKDTree(o.q[v]); o.sp,o.sn=o.q[v],o.nv[v]
        s=np.unique(o.T); s=s[o.q[s,2]>f.z(f.h['eye']+110)]; o.dirs=unit(o.q[s]-o.c); o.rad=np.linalg.norm(o.q[s]-o.c,axis=1); o.dt=cKDTree(o.dirs)
    def at(o,d,lift=0.):
        d=unit(np.asarray(d,float)); g,k=o.dt.query(d,k=5); w=1/(g+.02)**2; r=(o.rad[k]*w).sum(-1)/w.sum(-1); return o.c+d*(r+lift)[...,None] if np.ndim(lift) else o.c+d*(r[...,None]+lift)
    def frame(o,p): d=unit(p-o.c); return np.degrees(np.arctan2(d[...,0],-d[...,1])),np.degrees(np.arcsin(np.clip(d[...,2],-1,1))),d
    def inside(o,p,soft=3.): a,e,d=o.frame(p); from hide import noise as nz; w=np.asarray(p,float).reshape(-1,3); j=(3.4*nz(w,.022,881,2)+3.0*nz(w,.0045,882,1)).reshape(np.shape(a)); g=e-np.interp(abs(a),*HL)+j; return np.clip(g/(soft*3.4),0,1)**1.6
def resample(P,m):
    "each strand to m points, evenly along it"
    l=np.r_[0,np.cumsum(np.linalg.norm(np.diff(P,axis=0),axis=1))]; return np.stack([np.interp(np.linspace(0,l[-1],m),l,P[:,i]) for i in range(3)],1)
def smooth(P,n):
    for _ in range(n): P=P.copy(); P[1:-1]=P[1:-1]*.5+.25*(P[:-2]+P[2:])
    return P
def braid(line,nrm,w,rng,count=700,period=None,tail=0.,taper=.65,M=150,start=.055,tie=None):
    "a three-strand plait along a line; nrm: outwards. The strands of a bundle turn about it a little, stray hairs stand off"
    n=max(20,int(np.linalg.norm(np.diff(line,axis=0),axis=1).sum()/.002)); P=smooth(resample(line,n),6); N=unit(smooth(resample(nrm,n),10)); T=unit(np.gradient(P,axis=0)); N=unit(N-T*(N*T).sum(1,keepdims=True)); B=np.cross(T,N); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(P,axis=0),axis=1))]; u=s/s[-1]; period=period or w*6.6
    W=w*(1-(1-taper)*u)*np.clip(s/start,.10,1)**.8; b=rng.integers(0,3,count); a=2*np.pi*s[None]/period+b[:,None]*2*np.pi/3; x=.92*W*np.sin(a); y=.40*W*np.sin(2*a); r=.35+.65*np.sqrt(rng.random(count)); th=rng.uniform(0,6.283,count); tw=th[:,None]+0*s[None]; rr=.70*W*r[:,None]; x=x+rr*np.cos(tw); y=y+rr*np.sin(tw)*.78; stray=rng.random(count)<.012; y=y+np.where(stray,.22,0)[:,None]*W*np.clip(np.sin(u*40+th[:,None]),0,1)
    if tail:   # below the tie the ends come loose
        k=np.clip((s-(s[-1]-tail))/tail,0,1); pinch=np.exp(-((s-(s[-1]-tail))/.008)**2); x=x*(1-.6*pinch); y=y*(1-.6*pinch); open_=k[None]*W[-1]*1.0; x=x*(1-k)+(r*np.cos(th))[:,None]*(W*.7+open_*(1-k)*1.2); y=y*(1-k)+(r*np.sin(th))[:,None]*(W*.7+open_*(1-k)*1.2)
    H=P[None]+B[None]*x[...,None]+N[None]*y[...,None]; H=np.stack([resample(h_,M) for h_ in H]) if n!=M else H; return H+np.cumsum(rng.normal(0,.000012,H.shape),1)
def rings(line,where,r,rng,h=.030,turns=7,bronze=(.075,.040,.021)):
    "a wound copper clasp on a braid"
    import extras as X; l=np.r_[0,np.cumsum(np.linalg.norm(np.diff(line,axis=0),axis=1))]; o=[]
    for w in where: p=np.array([np.interp(l[-1]*w,l,line[:,i]) for i in range(3)]); q=np.array([np.interp(l[-1]*w+.01,l,line[:,i]) for i in range(3)]); k=X.wrap(p,unit(q-p),r=r,turns=turns,h=h); k['mat']='copper'; k['col']=np.clip(k['col']/k['col'].mean()*np.array(bronze),0,1); k['rough']=.32; k['coat']=.3; o.append(k)
    return o
def grow(sk,root,nrm,flow,length,rng,M=24,rise=.5,grav=2.2,lift=(.002,.010),stiff=.80,guard=None):
    p=root.copy(); d=unit(flow(p,0.)+nrm*rise); o=[p]; ds=(length/(M-1))[:,None]; hi=lift[0]+(lift[1]-lift[0])*rng.random(len(p))**1.5
    for k in range(1,M):
        t=k/(M-1); d=unit(d*stiff+(1-stiff)*unit(flow(p,t)+np.array([0,0,-1.])*grav*t)); q=p+d*ds; c=hi*np.minimum(k/4,1); _,i=sk.tree.query(q,k=4); n=unit(sk.sn[i].mean(1)); g=((q-sk.sp[i].mean(1))*n).sum(1); near=np.linalg.norm(q-sk.sp[i].mean(1),axis=1)<.035; q=q+(np.maximum(c-g,0)*near)[:,None]*n
        if guard is not None: q=guard(q)
        d=unit(q-p); p=p+d*ds; o.append(p)
    return np.stack(o,1)
def locks(H,rng,n,pull=.85,twist=0.):
    c=rng.choice(len(H),n,replace=False); _,k=cKDTree(H[c,0]).query(H[:,0]); u=np.linspace(0,1,H.shape[1])[None,:,None]; return H+(H[c][k]-H)*pull*np.clip(u*1.6,0,1)**1.2
def scalp(sk,count,rng,mask=None):
    m=lambda p,n,x,y,X_,Y:sk.inside(p)*(1 if mask is None else mask(p)); return sk.roots(m,count,rng)
def under(sk,rng,flow,count=16000,mask=None,length=.022):
    r,n=scalp(sk,count,rng,mask); return grow(sk,r,n,flow,np.full(len(r),length)*rng.uniform(.7,1.2,len(r)),rng,M=8,rise=.12,grav=0,lift=(.0006,.0014))
def baby(sk,rng,flow,count=2600,length=.013,mask=None):
    "the hairline's own small hairs: thin, short, no two alike, so that no hair begins at a line"
    def m(p,n,x,y,X_,Y): i=sk.inside(p,2.); return np.clip(i*6,0,1)*np.clip((.55-i)/.4,0,1)*(1 if mask is None else mask(p))
    r,n=sk.roots(m,count,rng); f=lambda p,t:flow(p,t)+.35*np.stack([np.sin(p@np.array([310,170,90.])),0*p[:,0],np.sin(p@np.array([-150,260,210.]))],1); return grow(sk,r,n,f,length*rng.uniform(.4,1.5,len(r)),rng,M=10,rise=.35,grav=0,lift=(.0003,.0022)),6.5e-5
def row(sk,x,a0,a1,lift,m=40,squeeze=0.):
    t=np.linspace(0,1,m); th=np.radians(a0+(a1-a0)*t); xx=x*(1-squeeze*t**1.5); r=np.sqrt(np.maximum(1-xx**2,.02)); d=np.c_[xx,-np.cos(th)*r,np.sin(th)*r]; return sk.at(d,(lift+.003)*np.clip(t*9,0,1)**.7-.003),d
def front(sk,x): 
    "the hairline's angle over the head at this distance from the middle"
    a=np.linspace(0,90,181); r=np.sqrt(1-x*x); d=np.c_[np.full(181,x),-np.cos(np.radians(a))*r,np.sin(np.radians(a))*r]; az=np.degrees(np.arctan2(d[:,0],-d[:,1])); el=np.degrees(np.arcsin(d[:,2])); return a[np.argmax(el>np.interp(abs(az),*HL))]
def hang(sk,p,d,end,w,m=60):
    "falls from p to the points of end, clear of the body"
    L_=np.array([p,p+d*.02,*end]); P=smooth(resample(L_,m),8); n=None
    for _ in range(6): P[3:]=sk.out(P[3:],np.full(m-3,w*1.3)); P=smooth(P,2)
    return P
def pack(parts,M=None,col=None):
    "groups of strands: (points, thickness[, colour])"
    o=[]
    for g in parts: H,r=g[:2]; o.append((H.astype('f4'),(np.linspace(1,.5,H.shape[1])[None]*r*np.random.default_rng(1).uniform(.8,1.25,(len(H),1))).astype('f4'),g[2] if len(g)>2 else None))
    return o
def braids(sk,rng):
    P=[];K=[]; back=lambda p,t:along(sk,p,[0,1.,.1]); P.append((under(sk,rng,back,32000,length=.034),1.0e-4)); P.append(feed(sk,rng,back,34000,.036)); P.append(baby(sk,rng,back,3600,.020)); f=sk.f
    for s in(1,-1):
        for i,(x,w) in enumerate([(.13,.0088),(.38,.0092),(.62,.0092),(.82,.0084)]):
            a0=front(sk,x)+[7,6,4,3][i]+rng.uniform(-1.5,3); line,d=row(sk,x*s,a0,[196,196,192,182][i],w*.5); e=line[-1]; zb=f.z(430)
            if i<2:
                P.append((braid(np.r_[line,[e+[-.012*s*i,.012,-.03]]],np.r_[d,d[-1:]],w,rng,count=1300,taper=.7,M=130),1.25e-4))
                if i==1:
                    top=sk.at(np.array([[.20*s,.93,-.10]]),.006)[0]; h_=hang(sk,top,np.array([0,.6,-.8]),[(.036*s,e[1]+.045,e[2]-.06),(.040*s,e[1]+.055,e[2]-.18),(.040*s,e[1]+.05,.075)],.017); P.append((braid(h_,np.tile([.1*s,1.,0],(len(h_),1)),.0148,rng,count=2600,tail=.06,M=260,taper=.72),1.3e-4)); K+=rings(h_,(.50,.86),.0245,rng,h=.030)
                continue
            if i<3: ex=[.026,.060,.094][i]*s; end=[(ex,e[1]+.022-.006*i,e[2]-.07),(ex*1.05,e[1]+.03,e[2]-.16),(ex*1.1,e[1]+.03,e[2]-.42)]
            else: end=[(.080*s,e[1]+.004,e[2]-.05),(.088*s,e[1]-.004,e[2]-.12),(.098*s,e[1]-.045,e[2]-.20),(.100*s,-.15,.25)]
            h_=hang(sk,e,np.array([0,.3,-1.]),end,w*1.25); full=np.r_[line,h_[2:]]; away=np.r_[d,np.tile([.25*s,1.,0] if i<3 else [.9*s,-.6,0],(len(h_)-2,1))]
            H=braid(full,away,w*1.0,rng,count=1500,tail=.05,M=230,taper=1.); P.append((H,1.25e-4)); K+=rings(full,(.80,.90) if i==3 else (.86,),w*1.75,rng,h=.026)
    return pack(P,230),K,(.016,.013,.012)
def bun(sk,rng):
    P=[];K=[]; mid=lambda p:np.clip((.50-np.abs(sk.frame(p)[2][:,0]))/.03,0,1)*(sk.frame(p)[2][:,2]>-.1); back=lambda p,t:along(sk,p,[0,1.,.25]); P.append((under(sk,rng,back,20000,mid,length=.03),1.0e-4)); P.append(feed(sk,rng,back,9000,.026,mask=mid)); P.append(baby(sk,rng,back,2400,.018,mask=mid)); r,n=scalp(sk,24000,rng,lambda p:1-mid(p)); H=grow(sk,r,n,lambda p,t:np.tile([0,.5,-1.],(len(p),1)),rng.uniform(.0035,.006,len(r)),rng,M=5,rise=.5,grav=0,lift=(.0003,.0008)); P.append((H,1.7e-4))
    top=sk.at(np.array([[0,.62,.80]]),.004)[0]; ax=unit(np.array([0,.45,1.]))
    for x,w in((0,.0056),(.17,.0056),(-.17,.0056),(.34,.0054),(-.34,.0054),(.46,.0042),(-.46,.0042)):
        line,d=row(sk,x,front(sk,x)+4+rng.uniform(-1.,3.5),122,w*.5,squeeze=.45); P.append((braid(line,d,w,rng,count=800,taper=1.,M=120),1.2e-4))
    e1=unit(np.cross(ax,[1,0,0])); e2=np.cross(ax,e1); a=np.linspace(0,2*np.pi*2.35,260); ra=.036-.0085*np.clip(a/6.283-1,0,1.4); C=top+ax*.004; line=C+ra[:,None]*(np.cos(a)[:,None]*e1+np.sin(a)[:,None]*e2)+ax*(.010+.021*np.clip(a/6.283-.75,0,1.2))[:,None]; out=(line-C)+ax*.02; P.append((braid(line,out,.0118,rng,count=2600,taper=1.,M=230,period=.060),1.3e-4)); g=rng.normal(0,1,(2200,3)); g=unit(g)*.024; g=g-ax*(g@ax)[:,None]*.3; a_=rng.uniform(0,6.28,2200); t=np.linspace(0,2.5,24); core=C+ax*.018+(np.cos(a_[:,None]+t)[...,None]*e1+np.sin(a_[:,None]+t)[...,None]*e2)*(.028*rng.random(2200)**.5)[:,None,None]+ax*(rng.uniform(-.014,.016,2200))[:,None,None]; P.append((core,1.3e-4))
    for s in(1,-1):
        p=top+np.array([.018*s,.022,-.006]); down=[sk.at(np.array([[.20*s,.95,.1]]),.010)[0],sk.at(np.array([[.34*s,.9,-.35]]),.012)[0],(.060*s,sk.c[1]+.055,sk.c[2]-.15),(.072*s,sk.c[1]+.055,sk.c[2]-.42)]; h_=hang(sk,p,np.array([0,.6,-.6]),down,.009); P.append((braid(h_,np.tile([.5*s,1,0],(len(h_),1)),.0082,rng,count=1500,tail=.05,M=230),1.25e-4)); K+=rings(h_,(.86,),.0150,rng,h=.026)
    return pack(P,230),K,(.016,.013,.012)
def curls(sk,rng,nl=1500,per=26,length=.030):
    top=lambda p:np.clip((sk.frame(p)[1]-np.interp(abs(sk.frame(p)[0]),[0,50,70],[20,14,-90]))/2,0,1); r,n=scalp(sk,nl,rng,top); a,e,d=sk.frame(r); nl=len(r); ax=unit(n*.75+rng.normal(0,.35,n.shape)+np.array([0,0,-.35])*(e<20)[:,None]+np.array([0,-.10,.25])*((abs(a)<50)&(e<45))[:,None]); L_=length*rng.uniform(.65,1.25,nl)*np.interp(e,[-45,-5,30],[.6,.8,1.05]); M=60; u=np.linspace(0,1,M); e1=unit(np.cross(ax,rng.normal(0,1,ax.shape))); e2=np.cross(ax,e1); turns=rng.uniform(2.0,3.2,nl); R_=rng.uniform(.0042,.0066,nl); ph=rng.uniform(0,6.28,nl); sg=rng.choice([-1,1],nl); an=sg[:,None]*turns[:,None]*6.283*u+ph[:,None]; rad=R_[:,None]*np.clip(u*4,0,1)*(1.05-.35*u); P=r[:,None]+ax[:,None]*(L_[:,None]*u)[...,None]+(np.cos(an)*rad)[...,None]*e1[:,None]+(np.sin(an)*rad)[...,None]*e2[:,None]+np.array([0,0,-.010])*u[None,:,None]**2
    P=sk.out(P,np.minimum(u*.02,.004)[None]*np.ones(P.shape[:2])); T=unit(np.gradient(P,axis=1)); o1=unit(np.cross(T,ax[:,None])); o2=np.cross(T,o1); k=np.repeat(np.arange(nl),per); q=rng.normal(0,1,(len(k),2)); q=q/np.linalg.norm(q,axis=1,keepdims=True)*rng.random((len(k),1))**.5*.0021; H=P[k]+(o1[k]*q[:,:1,None]+o2[k]*q[:,1:,None])*(1-.5*u)[None,:,None]; H=H+np.cumsum(rng.normal(0,.00003,H.shape),1)
    return pack([(H,1.2e-4),(under(sk,rng,lambda p,t:unit(p-sk.c),16000,length=.012),1.1e-4),baby(sk,rng,lambda p,t:unit(p-sk.c)+[0,.3,.2],3000,.016)],60),[],(.013,.009,.007)
def along(sk,p,v): nn=unit(p-sk.c); g=np.array([v]); return unit(g-nn*(g*nn).sum(1,keepdims=True)+[0,0,1e-6])
def feed(sk,rng,flow,count=30000,length=.058,mask=None):
    "the hairs of the front, combed flat from an uneven hairline into the first braids"
    def m(p,n,x,y,X_,Y): i=sk.inside(p,3.); a,e,_=sk.frame(p); g=e-np.interp(abs(a),*HL); return np.clip(i*2.2,0,1)*np.clip((26-g)/9,0,1)*(1 if mask is None else mask(p))
    r,n=sk.roots(m,count,rng); H=grow(sk,r,n,flow,length*rng.uniform(.55,1.25,len(r)),rng,M=16,rise=.12,grav=0,lift=(.0005,.0030)); return locks(H,rng,260,pull=.45),7.5e-5
def tufts(H,sk,rng,nl,pull,wide=.0016,bend=.008,flick=.006):
    "hair gathers in locks: wide at the skin, a point at the end, each with its own bend, the ends flick out"
    M=H.shape[1]; u=np.linspace(0,1,M)[None,:,None]; c=rng.choice(len(H),nl,replace=False); _,k=cKDTree(H[c,0]).query(H[:,0]+rng.normal(0,wide,(len(H),3))); C=H[c]; T=unit(C[:,-1]-C[:,0]); up=unit(C[:,0]-sk.c); sd=np.cross(T,up)
    am=rng.uniform(-1,1,nl)*bend; fl=rng.uniform(-.3,1.,nl)*flick; C=C+(sd*am[:,None])[:,None]*np.sin(u*np.pi*1.2)*np.clip(u*1.5,0,1)+(up*fl[:,None])[:,None]*np.clip((u-.45)/.55,0,1)**2*1.3
    t=np.clip(u*1.7,0,1); t=t*t*(3-2*t)*pull; return H+(C[k]-H)*t
def crop(sk,rng,count=38000,nl=620):
    "short ragged hair: thin pointed locks that lie over one another, thrown from a whorl at the back over the forehead to one side, wispy round the ears and down the nape"
    W=sk.at(np.array([[.34,.50,.80]]))[0]; r,n=scalp(sk,count,rng); a,e,d=sk.frame(r); fr=np.clip((62-abs(a))/45,0,1)*np.clip((e+5)/22,0,1)
    def flow(p,t):
        nn=unit(p-sk.c); f=unit(p-W); aa,ee,_=sk.frame(p); k=(np.clip((75-abs(aa))/40,0,1)*np.clip((ee-6)/22,0,1))[:,None]; low=np.clip((20-ee)/30,0,1)[:,None]; w=.30*np.stack([np.sin(p@np.array([90,50,60.])+1),0*p[:,0],np.sin(p@np.array([-60,70,80.]))],1); f=f+np.array([-3.2,.45,.75])*k*(1-.45*t)+np.array([0,1.15,-.75])*low+w; return unit(f-nn*(f*nn).sum(1,keepdims=True))
    M=34; cr=np.clip((e-20)/35,0,1); L_=(np.interp(e,[-40,-12,10,35,70],[.052,.048,.038,.070,.088])*(1-.22*fr*np.clip((60-e)/30,0,1)))*rng.uniform(.70,1.12,len(r)); side=np.clip((abs(a)-60)/20,0,1)*np.clip((115-abs(a))/20,0,1)*np.clip((25-e)/20,0,1); L_*=1-.35*side
    H=grow(sk,r,n,flow,L_,rng,M=M,rise=.75,grav=.12,lift=(.001,.015),stiff=.85); H=tufts(H,sk,rng,nl,.975,wide=.0015,bend=.012,flick=.010); H=tufts(H,sk,rng,2200,.25,bend=.002,flick=.002); u=np.linspace(0,1,M)[None]; H=sk.out(H,np.clip(u*.01,.0004,.003)*np.ones(H.shape[:2])); H=H+np.cumsum(rng.normal(0,.00004,H.shape),1)
    return pack([(H,.72e-4),feed(sk,rng,flow,5000,.030),baby(sk,rng,flow,2600,.018),(under(sk,rng,lambda p,t:unit(p-W),18000),1.1e-4)],40),[],(.120,.040,.010)
def sweep(sk,rng,count=40000,cut=.30):
    long=lambda p:np.clip((cut-sk.frame(p)[2][:,0])/.02,0,1); r,n=scalp(sk,count,rng,long); a,e,d=sk.frame(r); f=sk.f; f_y=f.y(f.h['mid']['fore'][0][0]); 
    def flow(p,t):
        nn=unit(p-sk.c); over=np.clip((nn[:,0]+.75)/.5,0,1)[:,None]; g=np.array([-1.,.18,.05])*over+np.array([-.10,.10,-1.])*(1-over); return unit(g-nn*(g*nn).sum(1,keepdims=True)*.9)
    def guard(q):
        low=(q[:,2]<f.z(f.h['brow'][1][1]-18))&(q[:,1]<sk.c[1]-.035); lim=-.050-.012*np.clip((f.z(f.h['brow'][1][1])-q[:,2])/.05,0,1); q[:,0]=np.where(low,np.minimum(q[:,0],lim),q[:,0]); return q
    L_=(.30-.10*np.clip((d[:,1]+.2),0,1))*rng.uniform(.72,1.14,len(r)); H=grow(sk,r,n,flow,L_,rng,M=60,rise=1.1,grav=1.6,lift=(.003,.024),stiff=.83,guard=guard); u=np.linspace(0,1,60)[None,:,None]; c=rng.choice(len(H),520,replace=False); _,k=cKDTree(H[c,0]).query(H[:,0]); H=H+(H[c][k]-H)*np.where(rng.random(len(H))<.09,.35,.95)[:,None,None]*np.clip(u*1.8,0,1); ph=rng.uniform(0,6.28,520)[k][:,None,None]; w=np.clip(u*2.2-.35,0,1)*.015; s=u*L_[c][k][:,None,None]; H=H+w*(np.sin(s*2*np.pi/.075+ph)*np.array([0,1.,0])+np.cos(s*2*np.pi/.082+ph)*np.array([.7,0,0])); H=sk.out(H,np.clip(u[...,0]*.05,.0006,.004)*np.ones(H.shape[:2]))
    r,n=scalp(sk,24000,rng,lambda p:1-long(p)); S=grow(sk,r,n,lambda p,t:np.tile([0,.5,-1.],(len(p),1)),rng.uniform(.003,.0055,len(r)),rng,M=5,rise=.5,grav=0,lift=(.0003,.0008)); return pack([(H,.62e-4),baby(sk,rng,lambda p,t:np.tile([-1.,.3,.5],(len(p),1)),1800,.022,long),(S,1.5e-4,(.075,.060,.052)),(under(sk,rng,lambda p,t:np.tile([-1.,.2,.1],(len(p),1)),12000,long),1.2e-4)],70),[],(.80,.72,.625)
STYLE=dict(f0=braids,f1=crop,f2=bun,f3=curls,f4=sweep)
if __name__=='__main__':
    for n in sys.argv[1:]:
        sk=Skull(n); G,K,c=STYLE[n](sk,np.random.default_rng(5)); np.savez(f'hair_{n}.npz',**{f'hair{i}':g[0] for i,g in enumerate(G)},**{f'hairr{i}':g[1] for i,g in enumerate(G)},**{f'haircol{i}':np.array(g[2] or c) for i,g in enumerate(G)},**{f'part{i}':np.array(p,dtype=object) for i,p in enumerate(K)}); print(n,[g[0].shape[:2] for g in G])
