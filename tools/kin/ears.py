"""Animal ears that grow out of the skull, by rule for any head: the cup's inner skin runs down into a canal, a low lip closes it in
front along whatever skull is there, and the skull itself opens under it (seated())."""
import numpy as np
from scipy.spatial import cKDTree
# height, width, roundness, cup, where on the head (cm from between the eyes), lean, turn, back: per kin, woman then man
KINDS={'panther':(dict(height=6.9,width=6.6,rnd=.8,seat=(5.4,4.4,4.6),lean=36,turn=30,back=6),dict(height=6.2,width=6.6,rnd=.8,seat=(6.2,4.6,3.7),lean=36,turn=30,back=6)),
       'wolf':(dict(height=9.4,width=7.4,rnd=.20,cup=1.0,seat=(4.9,4.8,3.9),lean=20,turn=20,back=4),dict(height=9.8,width=8.0,rnd=.20,cup=1.0,seat=(5.6,5.0,3.5),lean=20,turn=20,back=4)),
       'fox':(dict(height=11.8,width=7.7,rnd=.26,cup=1.0,seat=(4.7,4.8,4.4),lean=19,turn=16,back=3),dict(height=12.2,width=8.3,rnd=.26,cup=1.0,seat=(5.3,5.0,4.2),lean=19,turn=16,back=3))}
LIP=.12; DEEP=2.3; SINK=1.6      # cm: the lip over the skull, how far the canal goes in, how far the cup's back wall goes under the skin
_s=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((np.asarray(x,float)-a)/(b-a),0,1))
_u=lambda q:q/np.maximum(np.linalg.norm(q,axis=-1,keepdims=True),1e-9)
def _smooth(q,n):
    for _ in range(n): q=np.r_[q[:1],(q[:-2]+2*q[1:-1]+q[2:])/4,q[-1:]]
    return q
def ear(skull,height=6.2,width=5.6,rnd=.55,cup=1.0,seat=(5.0,3.4,7.2),lean=26,turn=28,back=8,thick=.20,nv=46,na=40,low=16,front=22):
    """One ear (the +x one), cm. skull = (points, normals) of the head it stands on. rnd: 1 round like a leopard's, 0 pointed like a wolf's.
    Gives points, faces, outside (1) or inside (0), v (0 low, 1 tip), a (-1..1 across), its up, how deep in the canal, the mouth's loop, the way in."""
    def rot(ax,d): c,s=np.cos(np.radians(d)),np.sin(np.radians(d)); return {'x':np.array([[1,0,0],[0,c,-s],[0,s,c]]),'y':np.array([[c,0,s],[0,1,0],[-s,0,c]]),'z':np.array([[c,-s,0],[s,c,0],[0,0,1]])}[ax]
    R=rot('y',lean)@rot('x',-back)@rot('z',turn); up=R@np.array([0,0,1.]); set_=lambda q:q@R.T+np.array(seat)-up*SINK
    S,SN=skull; tr=cKDTree(S)
    def over(q):      # height over the skull, and the skull's way out there
        d,j=tr.query(q.reshape(-1,3),k=6); w=1/(d+.15)**2; w/=w.sum(1,keepdims=True); n=_u((SN[j]*w[...,None]).sum(1)); return (((q.reshape(-1,3)[:,None]-S[j])*SN[j]).sum(2)*w).sum(1).reshape(q.shape[:-1]),n.reshape(q.shape)
    def shell(v,a):
        p=1.15+2.0*rnd; r=width/2*np.clip(1-v**p,0,1)**(.5+.42*(1-rnd)); r=np.maximum(r,.02)*(.80+.20*np.clip(v*3,0,1))*(1-.16*np.clip((v-.45)/.55,0,1)**2)
        most=np.radians(118*(1-v)**.8+66*(1-(1-v)**.8)); th=most*a; dep=cup*(1-.45*v)
        P=np.stack([r*np.sin(th)/np.sin(np.minimum(np.radians(90),most)),r*(np.cos(th)-np.cos(most))*dep+.35*np.sin(np.pi*v),height*v],2)      # opens to -y
        N=_u(np.cross(np.gradient(P,axis=1),np.gradient(P,axis=0))); N[N[...,1]>0]*=-1
        e=np.clip((1-np.abs(a))*6,0,1)*np.clip((1-v)*8,0,1); G=lambda q,m,s_: np.exp(-((q-m)/s_)**2)
        # thick and fleshy low down, a thin rim; two folds of gristle running up out of the canal, one across
        fl=.45*(1-v)**2.2+.85*(1-v)**.9*(G(a,.50,.12)+.85*G(a,-.46,.11))+.28*G(v,.66,.06)*G(a,.02,.40)-.10*G(a,0,.2)*(1-v)
        rim=.10*G(np.maximum(np.abs(a),v),.93,.05); return P,P+N*((thick+fl*width/6+rim)*np.sqrt(e))[...,None]
    # where the inner skin meets the skull, column by column: there the mouth of the canal begins
    a=np.linspace(-1,1,na); fine=np.linspace(0,.85,90); h=over(set_(shell(fine[:,None]*np.ones((1,na)),a[None]*np.ones((90,1)))[1]))[0]
    vc=np.array([fine[np.where(h[:,j]<LIP+.10)[0].max()] if (h[:,j]<LIP+.10).any() else .10 for j in range(na)]); vc=np.clip(_smooth(vc,6),.10,.70)
    v=np.vstack([vc*np.linspace(0,1,low+1)[:,None],vc+(1-vc)*np.linspace(0,1,nv-low)[1:,None]]); A=a[None]*np.ones((nv,1)); P,I=(set_(q) for q in shell(v,A)); wi=I[low]
    # the lip across the front, on the skull, a little bowed out
    t=np.linspace(0,1,front+2)[1:-1,None]; out=R@np.array([0,-1.,0]); span=np.linalg.norm(wi[0]-wi[-1]); lip=wi[-1]*(1-t)+wi[0]*t+out*span*.30*np.sin(np.pi*t)**.8
    for _ in range(3): h_,n_=over(lip); lip=lip-n_*(h_-LIP*np.sin(np.pi*t[:,0])**.3)[:,None]
    loop=np.vstack([wi,lip]); mid=loop.mean(0); axis=-_u(over(loop)[1].mean(0)); 
    goal=mid+_u(-out-(-out@axis)*axis)*span*.10; s=1-np.linspace(0,1,low+1)[:,None]        # 0 at the mouth, 1 at the bottom of the canal
    rad=1-.96*s**1.0; dep=DEEP*(1-(1-s)**1.45)
    flat=loop-((loop-mid)@axis)[:,None]*axis; hgt=((loop-mid)@axis)[:,None]
    even=flat.copy()
    for _ in range(14): even=(np.roll(even,1,0)+2*even+np.roll(even,-1,0))/4        # the canal is rounder than its mouth
    ring=[ (goal*(1-(1-s_)**1.5)+mid*(1-s_)**1.5)+(flat+(even-flat)*_s(0,.35,s_)-mid)*r_+axis*(hgt*(1-s_)**1.5+d_) for s_,r_,d_ in zip(s[:,0],rad[:,0],dep[:,0])]; ring=np.array(ring); I[:low+1]=ring[:,:na]
    fr=ring[:,na:]; full=np.vstack([wi[-1:],lip,wi[:1]]); n_=over(full)[1]; away=_u((full-mid)-((full-mid)*n_).sum(1)[:,None]*n_); end=.6+.4*np.sin(np.pi*np.linspace(0,1,len(full)))[:,None]**.6; roll=[]
    for x,y in((.22,.08),(.55,.0),(.85,-.6)):      # the lip lies down on the skull and ends under its skin
        q=full+away*x*end; h_,m_=over(q); roll.append(q-m_*np.maximum(h_-y,0 if y>=0 else .5)[:,None])
    roll=np.array(roll)
    wo=P[low].copy(); nw=over(wo)[1]; aw=_u((wo-mid)-((wo-mid)*nw).sum(1)[:,None]*nw); P[:low]=np.array([wo+aw*.22*x-nw*(wo_h+.9)*x for x in 1-np.linspace(0,1,low+1)[:-1] for wo_h in[np.maximum(over(wo)[0],0)[:,None]]])      # the back wall ends just under the skin
    # one mesh: outside, inside, and the front wall between the cup's two edges
    n=nv*na; pts=np.vstack([P.reshape(-1,3),I.reshape(-1,3),fr.reshape(-1,3),roll.reshape(-1,3)]); F=[]
    for i in range(nv-1):
        for j in range(na-1): q=[i*na+j,i*na+j+1,(i+1)*na+j+1,(i+1)*na+j]; F+=[q,[n+k for k in q[::-1]]]
    for i in range(nv-1):
        for j in(0,na-1): q=[i*na+j,(i+1)*na+j,n+(i+1)*na+j,n+i*na+j]; F.append(q if j==0 else q[::-1])
    m=len(t); at=lambda i,j: 2*n+(low+1)*m+(i-low-1)*(m+2)+j+1 if i>low else 2*n+i*m+j if 0<=j<m else n+i*na+(na-1 if j<0 else 0)
    for i in range(low+3):
        for j in range(-1,m):
            q=[at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1)]
            F.append(q)
    can=np.r_[_s(.06,.42,s)[:,0],np.zeros(nv-low-1)][:,None]*np.ones((1,na)); near=np.exp(-((v-vc)/.15)**2)*(v>vc)*np.exp(-(A/.55)**2); can=np.clip(can+.80*near,0,1)
    k_=(low+1)*m; e_=3*(m+2); fc=np.r_[np.repeat(_s(.06,.42,s)[:,0],m),np.zeros(e_)]; fv=np.r_[np.repeat(.22*np.linspace(0,1,low+1),m),np.repeat([.12,.06,.0],m+2)]; fo=np.r_[np.zeros(k_),np.ones(e_)]; fa=np.r_[np.tile(1-2*t[:,0],low+1),np.tile(np.linspace(1,-1,m+2),3)]
    ro=lambda x,y,z:np.r_[np.ravel(x),np.ravel(y),np.ravel(z)]
    return dict(Q=pts,F=F,out=ro(np.ones(n),np.zeros(n),fo),v=ro(v,v,fv),a=ro(A,A,fa),up=up,canal=ro(np.zeros(n),can,fc),loop=loop,axis=axis,mid=mid,goal=goal,wall=na,front=np.r_[np.zeros(2*n),np.ones(k_+e_)])
def seated(kin,w,Y,T,N,use,E):
    """The left ear on this head, how the head's skin has to give way under both ears (cm), and where its fur stops.
    Y, N: skin points and normals; use: which count as skull; E: the skin's edges (pairs)."""
    e=ear((Y[use],N[use]),**KINDS[kin][0 if w else 1]); D=np.zeros_like(Y); hole=np.zeros(len(Y)); ax=e['axis']; b1=_u(np.cross(ax,[0,1.,0])); b2=np.cross(ax,b1)
    for sg in(1,-1):
        M=Y*[sg,1,1]; q=M-e['mid']; h=q@ax; xy=np.c_[q@b1,q@b2]; l=e['loop']-e['mid']; L=np.c_[l@b1,l@b2]; L2=np.roll(L,-1,0)
        ok=(np.linalg.norm(q,axis=1)<9)&(np.abs(h)<3.5)&use; c=((L[None,:,1]>xy[:,None,1])!=(L2[None,:,1]>xy[:,None,1]))&(xy[:,None,0]<(L2-L)[None,:,0]*(xy[:,None,1]-L[None,:,1])/np.where(np.abs((L2-L)[:,1])<1e-9,1e-9,(L2-L)[:,1])[None]+L[None,:,0]); ins=(c.sum(1)%2==1)&ok
        dist,j=cKDTree(L).query(xy); X=E[ins[E[:,0]]!=ins[E[:,1]]]; X=X[ok[X].all(1)]; snap=np.zeros(len(Y),bool); snap[np.where(dist[X[:,0]]<dist[X[:,1]],X[:,0],X[:,1])]=True
        # the skin's points nearest the mouth go onto it, under the lip; those within meet in one spot behind the canal
        to=e['loop'][j]+ax*.16; away=_u((e['loop']-e['mid'])[j]-((e['loop']-e['mid'])@ax)[j][:,None]*ax); wall=np.where(j<e['wall'],np.sin(np.pi*np.clip(j/(e['wall']-1.),0,1))**.5,0)[:,None]; to+=away*(.26+.36*wall)+ax*(.45*wall-.12*(1-wall)); d=np.zeros_like(Y); d[snap]=(to-M)[snap]; deep=ins&~snap; d[deep]=ax*(DEEP+4.4)+(e['goal']-e['mid'])-(xy[deep]*.88)@np.c_[b1,b2].T; D+=d*[sg,1,1]; hole[deep]=1; hole[snap]=np.maximum(hole[snap],.12)
    return e,D,hole
def other(Q,F): return Q*[-1,1,1],[f[::-1] for f in F]
