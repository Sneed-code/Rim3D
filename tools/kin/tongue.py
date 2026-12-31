"""The kin's tongue (docs/design/kin.md): one shape by rule for every animal, lying behind the lower teeth at rest, and the poses it is
moved between: Reach (flat, just over the lip), Hang (panting, long over the lip) and Up (curled up to the nose); Side swings the tip.
Every pose is made on that head's own open mouth, over its own teeth and lip."""
from face import *
unit=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)
SHAPE=dict(panther=dict(out=5.2,wide=2.7,rough=1.),wolf=dict(out=5.7,wide=2.75,rough=.35,even=True),fox=dict(out=6.0,wide=2.3,rough=.35),lizard=dict(out=7.0,wide=1.35,rough=.2,fork=True),snake=dict(out=8.5,wide=1.0,rough=.1,fork=True))   # cm past the lip, how wide out there; a cat's is rougher; even: as broad behind the lip as past it, a wolf's or a dog's
JAW=dict(Reach=.46,Hang=.62,Up=.34)   # how far the jaw is open in each (KinArt.h has the same numbers)
RINGS,ROUND,BEHIND=44,28,.46             # BEHIND: the part of the tongue that stays behind the lip
def curve(P,n=400):
    "a smooth line through points (y,z), by even steps"
    P=np.asarray(P,float); t=np.r_[0,np.cumsum(np.sqrt(np.linalg.norm(np.diff(P,axis=0),axis=1)))]; from scipy.interpolate import PchipInterpolator as I; u=np.linspace(0,t[-1],n); C=np.c_[I(t,P[:,0])(u),I(t,P[:,1])(u)]
    for _ in range(350): C[1:-1]=.5*C[1:-1]+.25*(C[2:]+C[:-2])
    return C
def at_length(C,l):
    s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(C,axis=0),axis=1))]; return np.c_[np.interp(l,s,C[:,0]),np.interp(l,s,C[:,1])],s[-1]
def smooth(s,x,y):
    from scipy.interpolate import PchipInterpolator as I; return I(x,y)(s)
def skin(line,wide,thick,cup,s,round_=.80,groove=.22):
    "a tongue's body round a line in the middle plane"
    d=unit(np.gradient(line,axis=0)); up=np.c_[d[:,1],-d[:,0]]; a=np.linspace(0,2*np.pi,ROUND,endpoint=False); c,q=np.cos(a),np.sin(a)
    tip=np.sqrt(np.clip(1-np.clip((s-round_)/(1-round_),0,1)**2.2,0,1)); half=np.maximum(wide*tip,.02)[:,None]; x=np.sign(c)*np.abs(c)**.85*half
    h=thick[:,None]*np.maximum(tip,.12)[:,None]*np.where(q>0,.55,.45)*np.sign(q)*np.abs(q)**.8; k=(x/np.maximum(half,.02))
    h=h-np.where(q>0,1,.35)*groove*thick[:,None]*np.exp(-(k/.16)**2)*ss(0,.10,s)[:,None]*ss(1,.86,s)[:,None]+(cup[:,None]*k**2)*half
    return np.stack([x,line[:,None,0]+h*up[:,None,0],line[:,None,1]+h*up[:,None,1]],-1).reshape(-1,3)
def forked(P,s,x0=.76):
    "a lizard's: the last quarter split down the middle into two points that lean apart"
    Q=P.reshape(RINGS,ROUND,3).copy(); Q[-1,:,0]=Q[-2,:,0]; o=Q.copy(); a=np.linspace(0,2*np.pi,ROUND,endpoint=False); k=np.abs(np.cos(a))**.85; f=np.clip((s-x0)/(1-x0),0,1)
    for j in range(ROUND):
        at=s-(s-x0).clip(0)*(1-k[j])*.97; q=np.stack([np.interp(at,s,Q[:,j,i]) for i in range(3)],1); mid=np.stack([np.interp(at,s,Q[:,:,i].mean(1)) for i in range(3)],1); thin=(1-.70*f**1.5)[:,None]; q=mid+(q-mid)*np.c_[np.ones(RINGS),thin[:,0],thin[:,0]]; q[:,0]+=np.sign(np.cos(a[j]))*.42*f**1.3*k[j]; o[:,j]=q
    return o.reshape(-1,3)
def tongue(G,te,sex):
    w=sex=='CreatorFemale'; K=SHAPE[KIN]; k=1. if w else 1.18; J=carry(G); V,Y,near=G['V'],G['Y'],G['near']; s=np.linspace(0,1,RINGS)
    low=np.vstack([q['p'] for q in te if q['low'] and q['kind']=='tooth']); low=low[np.abs(low[:,0])<2.8]; f0=low[:,1].min(); row=low[(low[:,1]<f0+1.)&(np.abs(low[:,0])<.35)]; row=row if len(row) else low[(low[:,1]<f0+1.)&(np.abs(low[:,0])<.7)]; top=row[:,2].max(); mid=lambda P:np.abs(P[:,0])<.5
    d1=moved(G,J,dict(jawOpen=1.)); h1=hinge(G,1.); rides=np.linalg.norm(d1,axis=1); rides=rides>.8*np.percentile(rides[near],99)
    gums=low[(low[:,1]>f0+1.2)&(low[:,1]<f0+3.5)]; room=np.abs(gums[:,0]).min() if len(gums) else 1.2; narrow=np.clip(room*.92,.75,1.35); floor=low[:,2].min()+.25; back=min(f0+6.5,2.6)
    # at rest: on the floor of the mouth, the tip behind the front teeth
    L0=curve([(back,floor+1.3),(back-1.6,floor+.95),(f0+2.4,floor+.55),(f0+.55,floor+.45)]); l0=at_length(L0,0)[1]; rest=skin(at_length(L0,s*l0)[0],np.interp(s,[0,.4,1],[1.05*narrow,narrow,.85*narrow]),np.interp(s,[0,.5,1],[1.0,.85,.5])*k**.5,np.full(RINGS,.10),s)
    rest=forked(rest,s) if K.get('fork') else rest; out=dict(rest=rest); info={}
    for pose,jaw in JAW.items():
        O=Y+jaw*d1; h=(lambda q,j=jaw:q+j*(h1(q)-q)); T=h(row);  tt=T[T[:,2].argmax()]; lip=O[near&rides&mid(O)&(O[:,1]<T[:,1].min()+.3)]; lt=lip[lip[:,2].argmax()]; edge=max(tt[2]-(.55 if pose!='Up' else .2),lt[2]); lf=lip[lip[:,2]>lt[2]-1.2][:,1].min(); r=h(np.array([[0,back,floor+1.3],[0,back-1.6,floor+.95],[0,f0+2.6,floor+.6]]))[:,1:]
        thin=.60*k**.5; z=edge+thin*.45+.04; reach=K['out']*k
        if pose=='Reach': P=[(tt[1]+.4,z+.02),(lf-.2,z),(lf-.55*1.8*k,z-.12),(lf-1.9*k,z-.10)]; l1=None
        if pose=='Hang':
            a=np.radians(np.clip(np.interp(np.linspace(0,reach,40),[0,.4,1.7,reach*.7,reach],[18,46,82,88,74] if K.get('even') else [14,34,70,82,64]),0,90)); st=reach/39; p=np.array([lf+.35,z]); P=[(tt[1]+.9,z+.10),tuple(p)]; q=p.copy()
            for i,x in enumerate(a): q=q+st*np.array([-np.cos(x),-np.sin(x)]); P+= [tuple(q)] if i%6==5 or i==39 else []
        if pose=='Up':
            u=O[near&~rides&mid(O)&(O[:,2]>edge)&(O[:,2]<G['nz']+.3)]; uf=u[:,1].min(); nz=G['nz']; ff=min(lf+.1,uf); hi=max(nz-.35,z+1.6); P=[(tt[1]+.4,z),(lf-.1,z+.05),(.45*lf+.55*ff-.35,z+.30),(ff-.62,z+.36*(hi-z)+.1),(ff-.72,z+.7*(hi-z)),(uf-.34,hi)]
        C=curve(np.vstack([r,P])); S_=np.r_[0,np.cumsum(np.linalg.norm(np.diff(C,axis=0),axis=1))]; i=np.where(C[:,0]<=lf)[0][0]; L=np.where(s<BEHIND,s/BEHIND*S_[i],S_[i]+(s-BEHIND)/(1-BEHIND)*(S_[-1]-S_[i])); line=at_length(C,L)[0]
        wide=smooth(s,[0,.3,BEHIND,.80,1],[1.05*narrow,narrow,min(narrow,K['wide']*.40*k),K['wide']*.5*k*(.86 if pose!='Hang' else 1),K['wide']*.5*k*.9]); th=np.interp(s,[0,BEHIND,.8,1],[1.0,.66,.55,.38])*k**.5
        if K.get('even'): b=K['wide']*.5*k; wide=smooth(s,[0,.25,BEHIND,.80,1],[1.10*b,1.06*b,.97*b,1.02*b*(1 if pose=='Hang' else .93),.96*b]); th=th*np.interp(s,[0,BEHIND,1],[1,.85,.80])     # broad root, hardly narrower at the lip, thin
        out[pose]=skin(line,wide,th,np.interp(s,[0,BEHIND,.7,1],[.1,.18,.10,.02] if pose=='Hang' else [.1,.2,.26,.12]),s,.78 if K.get('even') else .975 if K.get('fork') else .80,.13 if K.get('even') else .22)
        if K.get('fork'): out[pose]=forked(out[pose],s)
        info[pose]=(O,h)
    past=np.clip((s-BEHIND*.7)/(1-BEHIND*.7),0,1); side=np.repeat(past**1.7,ROUND); out['Side']=np.c_[side*1.75*k,side*.45,side*.0]     # added to any of the three: the tip to its left
    if K.get('even'): lean=np.repeat(past**1.25,ROUND); out['Side']=np.c_[lean*1.6*k,lean*.15,-lean*.30*out['Hang'][:,0]]       # lies over to one side from the lip on, that edge lower
    n,m=RINGS,ROUND; F=[(i*m+j,i*m+(j+1)%m,(i+1)*m+(j+1)%m,(i+1)*m+j) for i in range(n-1) for j in range(m)]; F+=[tuple(range(m))[::-1],tuple((n-1)*m+j for j in range(m))]
    a=np.tile(np.arange(m)/m*2*np.pi,n); S=np.repeat(s,m); topside=ss(-.1,.4,np.sin(a)); x=np.cos(a); base=np.array([.40,.105,.095])*(1-S[:,None])+np.array([.56,.19,.175])*S[:,None]
    c=base*(1-(.36 if K.get('even') else .60)*np.exp(-(x/.11)**2)*topside*(.35+.65*np.sin(np.pi*np.clip(S*1.08,0,1))))[:,None]; c=c*(1-.25*(1-topside))[:,None]+np.array([.10,.075,.065])*(topside*np.exp(-((np.abs(x)-.42)/.22)**2)*(1-.75*S))[:,None]-np.array([.13,.075,.06])*(topside*ss(.72,1.,np.abs(x))*.8)[:,None]     # a paler coat down the middle, a dark groove, the underside darker
    if K.get('fork'): c=c*.55+np.array([.055,.02,.035]); c=c*(1-.55*ss(.70,.95,S))[:,None]      # dusky, the points nearly black
    v=np.exp(-((np.abs(x)-.45)/.07)**2)*(1-topside); c=c*(1-.45*v)[:,None]+np.array([.05,.01,.05])*v[:,None]                                                              # two veins under it
    return dict(p=rest,f=F,c=c,t=S,x=x*topside,poses={q:out[q] for q in JAW},side=out['Side'],info=info,open=h1(rest)-rest)
if __name__=='__main__':
    import sys; ask=sys.argv[1:] or ['Hang','Up']
    from pan1 import *
    from scipy.spatial import cKDTree

    for sex,n in(('CreatorFemale','F'),('CreatorMale','M')):
        G=settle(design(sex)); te=[q for q in teeth(G) if q['kind']!='tongue']; Q=tongue(G,te,sex)
        for pose in ask:
            O,h=Q['info'][pose]; O=over_eye(G,O); T=Q['poses'][pose]+(.6*Q['side'] if pose=='Hang' else 0); me=[q for q in G['F'] if G['near'][q].all()]; tr=np.array([(q[0],q[i],q[i+1]) for q in me for i in range(1,len(q)-1)]); N=np.zeros_like(O); np.add.at(N,tr.ravel(),np.repeat(np.cross(O[tr[:,1]]-O[tr[:,0]],O[tr[:,2]]-O[tr[:,0]]),3,0)); N=unit(N)
            d,i=cKDTree(O[G['near']]).query(T); i=np.where(G['near'])[0][i]; sd=((T-O[i])*N[i]).sum(1); print(KIN,sex,pose,'tip',np.round(T[-ROUND:].mean(0),1),'deepest in skin past the lip %.2f'%sd[Q['t']>BEHIND+.08].min())
            P={'body':(O/100,me,(.16,.15,.14)),'to':(T/100,Q['f'],(.5,.2,.2))}
            for j,(v,f,c) in enumerate(eyeballs(G)): P['eye%d'%j]=(v/100,f,(.6,.4,.05))
            for j,q in enumerate(te): P['t%d'%j]=((h(q['p']) if q['low'] else q['p'])/100,q['f'].tolist(),(.75,.70,.58))
            nm='to_%s_%s_%s'%(KIN,n,pose); scene(nm,P,dict(q=(32,4),s=(88,0)),(0,-.045,-.06),.42,res=[440,440],spp=10); Z=dict(np.load(nm+'_s.npz',allow_pickle=True)); Z['to_c']=Q['c']; np.savez(nm+'_s.npz',**Z)
