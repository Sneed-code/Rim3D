import numpy as np
def ear(height=6.2,width=5.6,rnd=.55,cup=1.0,seat=(5.0,3.4,7.2),lean=26,turn=28,back=8,thick=.22,nv=30,na=36,sink=1.6,flare=.0):
    """One ear (the +x one), cm: a cupped shell with an outside and an inside. rnd: 1 round like a leopard's, 0 pointed like a wolf's."""
    v=np.linspace(0,1,nv)[:,None]*np.ones((1,na)); a=np.linspace(-1,1,na)[None]*np.ones((nv,1))
    p=1.15+2.0*rnd; r=width/2*np.clip(1-v**p,0,1)**(.5+.42*(1-rnd))*(1+flare*np.sin(np.pi*v)); r=np.maximum(r,.02)
    r=r*(.86+.14*np.clip(v*4,0,1))
    th=np.radians(118*(1-v)**.8+66*(1-(1-v)**.8))*a; dep=cup*(1-.45*v)
    X=r*np.sin(th)/np.sin(np.minimum(np.radians(90),np.abs(th).max(1,keepdims=True))); Yb=-r*(np.cos(th)-np.cos(th[:,:1]))*dep
    P=np.stack([X,-Yb,height*v-sink*(1-v)**3*0],2)      # opens to -y
    P[...,1]+=.55*height*.12*v[...]**2*0+.35*np.sin(np.pi*v)*1.0
    # inside skin: a little in towards the opening
    du=np.gradient(P,axis=1);dv=np.gradient(P,axis=0); N=np.cross(du,dv); N/=np.maximum(np.linalg.norm(N,axis=2,keepdims=True),1e-9)
    N[N[...,1]>0]*=-1
    e=np.clip((1-np.abs(a))*6,0,1)*np.clip((1-v)*8,0,1); I=P+N*thick*e[...,None]**.5
    pts=np.vstack([P.reshape(-1,3),I.reshape(-1,3)]); n=nv*na; F=[]
    for i in range(nv-1):
        for j in range(na-1):
            q=[i*na+j,i*na+j+1,(i+1)*na+j+1,(i+1)*na+j]; F+=[q,[n+k for k in q[::-1]]]
    for i in range(nv-1):
        for j in(0,na-1): q=[i*na+j,(i+1)*na+j,n+(i+1)*na+j,n+i*na+j]; F.append(q if j==0 else q[::-1])
    out=np.r_[np.ones(n),np.zeros(n)]                     # 1 outside, 0 inside
    vv=np.r_[v.ravel(),v.ravel()]; aa=np.r_[a.ravel(),a.ravel()]
    def rot(ax,d): c,s=np.cos(np.radians(d)),np.sin(np.radians(d)); return {'x':np.array([[1,0,0],[0,c,-s],[0,s,c]]),'y':np.array([[c,0,s],[0,1,0],[-s,0,c]]),'z':np.array([[c,-s,0],[s,c,0],[0,0,1]])}[ax]
    R=rot('y',lean)@rot('x',-back)@rot('z',turn)
    up=R@np.array([0,0,1.]); Q=pts@R.T+np.array(seat)-up*sink
    return Q,F,out,vv,aa,up
def other(Q,F): return Q*[-1,1,1],[f[::-1] for f in F]
