"""One eye for every kin. iris() is the rule (docs/design/kin.md, Eyes); MakeHumanArtCommandlet.cpp's KinEyeCode is the same maths:
change both. Points q in iris radii from the iris's middle, x across and y up."""
import numpy as np
# inner: the iris next to the pupil; outer: towards its rim; pupil: half height, half width (the same = round). Linear colours.
EYES=dict(panther=dict(pupil=(.34,.34)),wolf=dict(pupil=(.33,.33)),fox=dict(pupil=(.66,.17)),lizard=dict(pupil=(.74,.13)),skink=dict(pupil=(.74,.13)),snake=dict(pupil=(.80,.10)))
ss=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((np.asarray(x,float)-a)/(b-a),0,1))
def _h(x,y): v=np.sin(x*12.9898+y*78.233)*43758.5453; return v-np.floor(v)
def fibre(ang,t,n,m):
    "soft noise in long cells from pupil to rim: n round the iris, m along it"
    x=(ang/6.2831853+.5)*n; y=t*m; i,j=np.floor(x),np.floor(y); u,v=x-i,y-j; u=u*u*(3-2*u); v=v*v*(3-2*v); k=(i+1)%n; i=i%n; s=n*.37
    return (_h(i+s,j)*(1-u)+_h(k+s,j)*u)*(1-v)+(_h(i+s,j+1)*(1-u)+_h(k+s,j+1)*u)*v
def iris(q,inner,outer,pupil):
    x,y=q[...,0],q[...,1]; r=np.hypot(x,y); ux=np.abs(x)/np.maximum(r,1e-4); h,w=pupil; off=(h*h-w*w)/(2*w)
    p=np.sqrt(off*off*ux*ux+h*h)-off*ux; t=np.clip((r-p)/np.maximum(1-p,.05),0,1); a=np.arctan2(y,x)
    f3=fibre(a,t,31,1.6); a2=a+(f3-.5)*.10*t; f1=fibre(a2,t,83,1.3); f2=fibre(a2,t,197,2.2); f=f1*.45+f2*.33+f3*.22
    k=ss(.10,.62,t+(f3-.5)*.34+(f1-.5)*.14)[...,None]; c=np.array(inner)*(1-k)+np.array(outer)*k
    c=c*(.42+1.16*ss(.18,.82,f))[...,None]                                                # pale fibres over a dark ground
    c=c*(1+.45*np.exp(-((t-.30-.16*(f3-.5))/.07)**2)*f1)[...,None]                         # the ruff where the two layers of fibres meet
    c=c*(1-.55*ss(.36,.14,fibre(a,t,19,3.1))*ss(.22,.36,t)*ss(.80,.55,t))[...,None]        # dark gaps between bundles
    c=c*(.25+.75*ss(.0,.10,t))[...,None]; c=c*(1-.93*ss(.74+.05*(f1-.5),1.0,r)**1.3)[...,None]  # a dark edge at the pupil, a wide dark rim
    if h>.77:      # a snake's (the longest slit): no fibres but fine metal grains, palest round the pupil, one dark line at the rim
        g=fibre(a,t,90,12)*.55+fibre(a,t,190,27)*.45; k=ss(.12,.95,t+(f3-.5)*.18)[...,None]; c=(np.array(inner)*(1-k)+np.array(outer)*k)*(.50+.95*ss(.15,.85,g))[...,None]*(1+.55*ss(.16,.0,t))[...,None]*(1-.92*ss(.86,1.0,r))[...,None]
    c=c*np.array([.80,.76,.72])
    return c*ss(p-.012,p+.018,r)[...,None]+.0012
def build(mid,R,yaw,look,kin,flat=.83):
    """an eyeball as three skins: the white (hardly seen on an animal), the sunk iris, and the clear wet dome over both. Points, faces, colours."""
    ir=.86; e=EYES[kin]; na=384; f=lambda n,m,o=0:[[o+i*m+j,o+i*m+(j+1)%m,o+(i+1)*m+(j+1)%m,o+(i+1)*m+j] for i in range(n-1) for j in range(m)]
    ph=np.linspace(0,2*np.pi,na,endpoint=False)[None]; Rz=np.array([[np.cos(yaw),-np.sin(yaw),0],[np.sin(yaw),np.cos(yaw),0],[0,0,1]]); put=lambda P:(P*[1,flat,1]).reshape(-1,3)*R@Rz.T+mid
    # iris: a shallow bowl under the dome, from its middle out to where it meets the white
    s=np.r_[0.001,np.linspace(.03,1.03,150)][:,None]; edge=np.cos(np.arcsin(ir)); x,z=s*ir*np.cos(ph),s*ir*np.sin(ph); dep=edge+.10*(1-s**2)*np.ones_like(ph); I=np.stack([x,-dep,z],2); q=np.stack([s*np.cos(ph),s*np.sin(ph)],2); ci=iris(q,look[0],look[1],e['pupil'])
    # white: from the iris's rim back, brown close to it as on real animals
    th=np.linspace(np.arcsin(ir)-.02,np.pi,60)[:,None]; W=np.stack([np.sin(th)*np.cos(ph),-np.cos(th)*np.ones_like(ph),np.sin(th)*np.sin(ph)],2); k=ss(0,.55,th-th[0])[...,None]; cw=(np.array([.02,.013,.009])*(1-k)+np.array([.13,.075,.055])*k)*np.ones(W.shape)
    # dome: bulges more than the ball does
    tc=np.linspace(0.0005,np.pi*.62,90)[:,None]; b=1.012+.075*np.exp(-(tc/.62)**4); D=np.stack([np.sin(tc)*np.cos(ph),-np.cos(tc)*np.ones_like(ph),np.sin(tc)*np.sin(ph)],2)*b[...,None]; D[...,0]/=np.where(tc<1.3,b,b); D[...,2]/=b
    n1=len(s); n2=len(th); P=np.vstack([put(I),put(W)]); F=f(n1,na)+f(n2,na,n1*na); return (P,F,np.vstack([ci.reshape(-1,3),cw.reshape(-1,3)])),(put(D),f(len(tc),na))
