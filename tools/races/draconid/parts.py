"""horns, head spikes with skin between them, ear fins, back and tail spikes, the tail. cm. every part: points, triangles, kind, along (0 root..1 tip), across"""
import os; os.environ['KIN']='lizard'
import numpy as np
from scipy.spatial import cKDTree as KT
from scipy.interpolate import CubicSpline
ss=lambda a,b,x:(lambda q:q*q*(3-2*q))(np.clip((np.asarray(x,float)-a)/(b-a),0,1)); unit=lambda v:v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)
def line(P,n): P=np.array(P,float); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(P,axis=0),axis=1))]; return CubicSpline(s/s[-1],P)(np.linspace(0,1,n))
def frames(C,up0):
    T=unit(np.gradient(C,axis=0)); U=np.zeros_like(C); u=np.array(up0,float)
    for i,t in enumerate(T): u=unit(u-(u@t)*t); U[i]=u
    return T,U,np.cross(T,U)
def grid(n,m,closed=True):
    k=m if closed else m-1; i,j=np.meshgrid(np.arange(n-1),np.arange(k),indexing='ij'); i,j=i.ravel(),j.ravel(); a=i*m+j; b=i*m+(j+1)%m; c=(i+1)*m+(j+1)%m; d=(i+1)*m+j; return np.r_[np.c_[a,b,c],np.c_[a,c,d]]
def part(p,t,kind,al,ac,**k): return dict(p=np.asarray(p,float),t=np.asarray(t),kind=kind,al=np.asarray(al,float),ac=np.asarray(ac,float),**k)
HORN=dict(m=([(6.4,7.0,4.2),(8.6,9.8,5.9),(11.6,14.,7.4),(13.8,18.5,8.4),(14.3,22.,9.8),(13.,24.4,12.2),(11.4,25.2,14.6)],3.1),f=([(5.9,7.0,3.9),(7.8,9.6,5.4),(10.2,13.2,6.8),(11.6,16.6,7.9),(11.5,19.6,9.5),(10.,21.6,11.8),(8.7,22.2,13.6)],2.5))
def horns(sex,L):
    out=[]; Q,R=HORN[sex]
    for sg in(1,-1):
        Q_=np.array(Q,float); Q_=np.vstack([Q_[0]+(Q_[0]-Q_[1])*.75-[0,0,.9],Q_]); C=line(Q_*[sg,1,1]+L,150); T,U,S=frames(C,(0,0,1)); s=np.linspace(0,1,150); m=40; a=np.linspace(0,2*np.pi,m,endpoint=False); n_=15.; ph=(s**.86)*n_; f=ph-np.floor(ph); ring=(.075*(1-f)**1.6-.03)*ss(1,.72,s)*ss(0,.03,s); r=R*(1-.93*s**1.25)*(1+.16*np.exp(-(s/.05)**2)); r=np.where(s>.97,r*np.sqrt(np.clip(1-((s-.97)/.031)**2,0,1)),r)
        rr=r[:,None]*(1+ring[:,None]*(1+.35*np.sin(a*3+ph[:,None]*.9))+.018*np.sin(a*9+s[:,None]*40)); P=C[:,None]+rr[...,None]*(np.cos(a)[None,:,None]*U[:,None]+.94*np.sin(a)[None,:,None]*S[:,None]); out.append(part(P.reshape(-1,3),grid(150,m),'horn',np.repeat(s,m),np.tile(a/2/np.pi,150),f=np.repeat(f,m),bone='head'))
    return out
def spine(b,out,lean,L,r,flat=.42,curl=.35,rows=14,m=14,bone='head',kind='spike',sharp=1.):
    "one back-swept spike, broad along its lean and thin across, a keel on its front edge"
    o,l=unit(np.array(out,float)),unit(np.array(lean,float)); s=np.linspace(0,1,rows); C=np.array([b-o*r*.55+(o*(t-.18*curl*t*t)+l*(t*.62+curl*.55*t*t))*L for t in s]); T=unit(np.gradient(C,axis=0)); sd=unit(np.cross(o,l)); P=[]
    for c,tg,t in zip(C,T,s):
        f=unit(np.cross(sd,tg)); w=r*(1-t)**(.82*sharp)+.015; P+=[c+f*np.cos(a)*w*(1.25 if np.cos(a)>0 else 1.)+sd*np.sin(a)*w*flat*(1-.35*abs(np.cos(a))) for a in np.linspace(0,2*np.pi,m,endpoint=False)]
    return part(P,grid(rows,m),kind,np.repeat(s,m),np.tile(np.linspace(0,1,m,endpoint=False),rows),bone=bone,tip=C[-1],base=b)
class Skin:
    def __init__(s,P,N,mask): s.i=np.where(mask)[0]; s.P,s.N=P,N; s.t=KT(P[s.i])
    def at(s,q): d,j=s.t.query(q,k=6); w=1/(d+.05)**2; w/=w.sum(-1,keepdims=True); j=s.i[j]; return (s.P[j]*w[...,None]).sum(-2),unit((s.N[j]*w[...,None]).sum(-2)),j[...,0]
def top(P,T,x,y):
    from embreex import rtcore_scene as rs; from embreex.mesh_construction import TriangleMesh
    S=rs.EmbreeScene(); TriangleMesh(S,P[T].astype('f4')); o=np.array([[x,y,60.]],'f4'); r=S.run(o,np.array([[0,0,-1]],'f4'),output=1); return np.array([x,y,60-r['tfar'][0]])
def web(A,B,sag,n=16,kind='web',bone='head',**k):
    "skin stretched between two edges (rows of points); hangs in towards the root, free edge scalloped"
    P=[];al=[];ac=[]; m=len(A)
    for i in range(n+1):
        u=i/n; h=4*u*(1-u)
        for j in range(m): P.append(A[j]*(1-u)+B[j]*u+sag[j]*h); al.append(j/(m-1)); ac.append(u)
    return part(P,grid(n+1,m,False),kind,al,ac,bone=bone,**k)
def ridge(sk,P,w,h,n=260,m=25,over=.0,lap=1.0,sg=1):
    "bony plates in a row along a line on the skin: P the line, w half widths, h heights; over: how far it leans to its outer side"
    C=line(np.array(P,float),n); q,nn,_=sk.at(C); C=q+nn*np.clip(((C-q)*nn).sum(1),-.1,.5)[:,None]
    for _ in range(6): C[1:-1]=(C[:-2]+2*C[1:-1]+C[2:])/4; nn[1:-1]=(nn[:-2]+2*nn[1:-1]+nn[2:])/4
    nn=unit(nn); t=unit(np.gradient(C,axis=0)); sd=unit(np.cross(t,nn))*sg; s=np.linspace(0,1,n); x=np.linspace(0,1,len(P)); W=np.interp(s,x,w)*(np.sqrt(np.clip(1-(2*s-1)**8,0,1))*.9+.1); H=np.interp(s,x,h)*(1-(2*s-1)**10*.9); L=np.r_[0,np.cumsum(np.linalg.norm(np.diff(C,axis=0),axis=1))]; ph=L/lap; f=ph-np.floor(ph); u=np.linspace(-1,1,m); o=[];al=[];ac=[];nu=[]
    for i in range(n):
        g=.16*(f[i]-.5)-.13*np.exp(-(min(f[i],1-f[i])/.035)**2)+.03; pr=(1-np.abs(u)**2.1)**.8; z=(H[i]+g)*pr-.35*(np.abs(u)**6)-.05; o.append(C[i]+sd[i]*(u*W[i]+over*H[i]*pr)[:,None]*(1+.05*f[i])+nn[i]*z[:,None]); al+=[f[i]]*m; ac+=list(u); nu+=[np.mod(np.sin(np.floor(ph[i])*12.9+w[0]*77)*4375.,1)]*m
    return part(np.array(o).reshape(-1,3),grid(n,m,False),'ridge',al,ac,f=np.array(nu))
def brows(sex,G,N):
    "the heavy slanting brow from the nose's bridge to the horn, and the ribs the crest stands on"
    L=G['lift']; Y=G['Y']; sk=Skin(Y,N,G['near']&~G['ins']&(G['er']>1.25)); k=.80 if sex=='f' else 1.; X=.93 if sex=='f' else 1.; e=np.array(G['balls'][0][0])*1.; e[0]=abs(e[0]); out=[]; tp=lambda x,y:top(Y,G['T'][G['near'][G['T']].all(1)],x+L[0],y+L[1])
    for sg in(1,-1):
        b=np.array([(.95*X,-7.6,-1.4),(1.9*X,-5.2,.3),(e[0]-1.9,-3.1,1.5),(e[0]-.1,-2.2,2.0),(e[0]+1.6,-.6,2.5),(e[0]+2.6,2.4,3.0),(e[0]+2.6,6.0,4.0)])*[sg,1,1]+L; out.append(ridge(sk,b,np.array([.5,1.0,1.5,1.7,1.6,1.4,1.3])*k,np.array([.25,.75,1.15,1.25,1.05,.8,.6])*k,over=.35,lap=2.7*k,sg=1))
        r=np.array([tp(sg*x*X,y) for x,y in((.75,-5.6),(1.5,-3.6),(2.4,-1.2),(3.4,2.2),(4.4,6.),(5.2,10.))]); out.append(ridge(sk,r,np.array([.3,.42,.5,.55,.6,.6])*k,np.array([.25,.5,.6,.6,.55,.4])*k,lap=1.9*k))
        j=np.array([(e[0]-1.6,-4.0,-2.2),(e[0]+.2,-2.3,-3.0),(e[0]+1.9,0.,-3.0),(e[0]+3.0,3.,-2.6),(e[0]+3.3,6.,-1.6)])*[sg,1,1]+L; out.append(ridge(sk,j,np.array([.5,.85,1.1,1.2,1.0])*k,np.array([.12,.3,.45,.45,.3])*k,lap=2.2*k))
    m=np.array([tp(0,y) for y in(-8.6,-6.,-3.4,-.6,3.,7.,11.)]); out.append(ridge(sk,m,np.array([.3,.42,.5,.55,.6,.65,.6])*k,np.array([.15,.4,.6,.7,.65,.55,.4])*k,lap=1.9*k)); return out
def crest(sex,G,N):
    "three rows of spikes over the crown, tallest at the back, with skin between them; then a row down the nape"
    w=sex=='f'; L=G['lift']; Y=G['Y']; T=G['T'][G['near'][G['T']].all(1)]; sk=Skin(Y,N,G['near']&~G['ins']); k=1.12 if w else 1.45; X=.9 if w else 1.; out=[]; rows=[]
    mid=[(0,-4.2,1.5),(0,-1.2,3.0),(0,2.6,4.8),(0,6.8,6.6),(0,11.,6.4)]; side=[(2.3*X,-3.0,.9),(3.3*X,-.2,1.9),(4.3*X,3.4,3.6),(5.1*X,7.2,5.6),(5.5*X,11.,5.0)]
    for R in(mid,side,[(-a,b,c) for a,b,c in side]):
        q=[]
        for x,y,h in R:
            b=top(Y,T,x+L[0],y+L[1]); _,n,_=sk.at(b); h=h*k*(.8 if w and x==0 else 1.); o=unit(n*[1,1,1]+np.array([np.sign(x)*.22 if x else 0,-.10,.75])); s=spine(b,o,(np.sign(x)*.10 if x else 0,.95,-.15),h,.40*h**.72+.16,flat=.40); out.append(s); q.append(s)
        rows.append(q)
    for s_ in(1,2):      # skin between the rows
        for a,b in zip(rows[0],rows[s_]):
            m=10; u=np.linspace(0,.80,m); A=a['base']+(a['tip']-a['base'])*u[:,None]; B=b['base']+(b['tip']-b['base'])*u[:,None]; d=-unit((a['tip']-a['base'])+(b['tip']-b['base'])); h=np.linalg.norm(a['tip']-a['base']); out.append(web(A,B,(u**1.3)[:,None]*d*h*.34,kind='web'))
    for q in rows:       # and along each row: a low fin from spike to spike
        for a,b in zip(q[:-1],q[1:]):
            m=8; u=np.linspace(-.05,.62,m); A=a['base']+(a['tip']-a['base'])*u[:,None]; B=b['base']+(b['tip']-b['base'])*(u*.55)[:,None]; d=-unit(b['tip']-b['base']); out.append(web(A,B,np.clip(u,0,1)[:,None]*d*np.linalg.norm(a['tip']-a['base'])*.22,n=8,kind='fin'))
    return out
def ears(sex,G,N):
    "a fin behind each cheek: bony ribs fanned back with skin between them"
    w=sex=='f'; L=G['lift']; out=[]; k=.74 if w else .70; root=np.array([8.6*(.93 if w else 1),6.6,-1.6])+L; sk=Skin(G['Y'],N,G['near']&~G['ins'])
    for sg in(1,-1):
        tips=[(13.2,15.0,5.2),(14.8,17.6,1.6),(14.9,17.0,-2.6),(13.4,13.8,-5.8),(11.2,10.2,-7.4)]; rb=[]; n=18
        for i,t in enumerate(tips):
            t=(np.array(t)-[8.6,6.6,-1.6])*k*(1.04 if w else 1.)+[8.6*(.93 if w else 1),6.6,-1.6]+L; f=i/4-.5; r0=root+np.array([-.9,0,-2.6*f*1.1]); b,_,_=sk.at(r0*[sg,1,1]); b=b*[sg,1,1]-[.5,0,0]; md=(b+t)/2+np.array([1.1,-.5,.35*(1-i/2)]); rb.append(line([b,md,t],n)*[sg,1,1])
        for C in rb:
            T,U,S=frames(C,(0,0,1)); s=np.linspace(0,1,n); m=8; a=np.linspace(0,2*np.pi,m,endpoint=False); r=(.42*(1-s)**.7+.05)*k; P=C[:,None]+r[:,None,None]*(np.cos(a)[None,:,None]*U[:,None]+np.sin(a)[None,:,None]*S[:,None]); out.append(part(P.reshape(-1,3),grid(n,m),'rib',np.repeat(s,m),np.tile(a/6.28,n),bone='head'))
        for A,B in zip(rb[:-1],rb[1:]):
            e=unit((A[-1]-A[0])+(B[-1]-B[0])); s=np.linspace(0,1,n)[:,None]; h=np.linalg.norm(A[-1]-A[0]); out.append(web(A[:-1],B[:-1],-(s[:-1]**2.2)*e*h*.20,n=12,kind='web',ear=True))
    return out
TAIL=dict(m=dict(px=[(688,303),(735,388),(795,452),(868,489),(930,483),(963,448),(962,407),(928,389)],r=[17.,16.2,13.8,10.2,6.4,4.3,2.9,1.5]),f=dict(px=[(680,800),(738,892),(800,950),(872,984),(930,976),(956,944),(951,911),(920,900)],r=[13.,12.6,10.8,8.2,5.1,3.5,2.3,1.2]))
def tail(sex,C,R,n=260,m=72):
    "the tail on its middle line C (rows of points) and thickness R; seams every few points for the belly plates are made by hide.py"
    T,U,S=frames(C,(0,.3,1)); a=np.linspace(0,2*np.pi,m,endpoint=False); up=np.cos(a); wd=np.sin(a); r=R[:,None]*(1+.07*np.maximum(up,0)**3-.03*np.maximum(-up,0)); P=C[:,None]+r[...,None]*(up[None,:,None]*U[:,None]*1.03+(.62+.22*np.linspace(0,1,len(C)))[:,None,None]*wd[None,:,None]*S[:,None]); s=np.linspace(0,1,len(C)); return part(P.reshape(-1,3),grid(len(C),m),'tail',np.repeat(s,m),np.tile(a/2/np.pi,len(C)),bone='tail'),T,U,S
