"""the head's bony form, in the skin itself so that scales run over it: heavy slanting brows from the nose's bridge to the horns, ribs over the crown to the crest, cheekbones, a plated snout"""
import numpy as np,parts
from parts import line,Skin,ss,unit
from scipy.spatial import cKDTree as KT
def curves(sex,G):
    L=np.array(G['lift'],float); Y=G['Y']; k=.80 if sex=='f' else 1.; X=.93 if sex=='f' else 1.; e=np.array(G['balls'][0][0])*1.; e[0]=abs(e[0]); T=G['T'][G['near'][G['T']].all(1)]; tp=lambda x,y:parts.top(Y,T,x+L[0],y+L[1]); o=[]
    for sg in(1,-1):
        o.append((np.array([(.95*X,-7.6,-1.4),(1.9*X,-5.2,.3),(e[0]-1.9,-3.1,1.5),(e[0]-.1,-2.2,2.0),(e[0]+1.6,-.6,2.5),(e[0]+2.6,2.4,3.0),(e[0]+2.6,6.0,4.0)])*[sg,1,1]+L,np.array([.9,1.5,1.8,1.9,1.9,1.9,1.9])*k,np.array([.35,1.3,2.3,2.7,2.5,1.9,1.1])*k,1.25))
        o.append((np.array([tp(sg*x*X,y) for x,y in((.75,-5.6),(1.5,-3.6),(2.4,-1.2),(3.4,2.2),(4.4,6.),(5.2,10.))]),np.array([.6,.8,.9,1.,1.,1.])*k,np.array([.2,.6,.9,1.0,.9,.6])*k,1.1))
        o.append((np.array([(e[0]-1.6,-4.0,-2.2),(e[0]+.2,-2.3,-3.0),(e[0]+1.9,0.,-3.0),(e[0]+3.0,3.,-2.6),(e[0]+3.3,6.,-1.6)])*[sg,1,1]+L,np.array([.8,1.3,1.8,2.0,1.8])*k,np.array([.1,.4,.75,.7,.3])*k,1.6))
    o.append((np.array([tp(0,y) for y in(-9.6,-7.,-4.4,-.6,3.,7.,11.)]),np.array([.6,.8,.9,.95,1.,1.,1.])*k,np.array([.1,.5,.8,1.1,1.1,.9,.6])*k,1.1)); return o
def fine(sex,G,P,N,cc):
    "the same ridges once more, crisp, for the skin's own relief: middle line, half width, height"
    o=[]
    hm=np.where(G['near']&~G['ins'])[0]; kt=KT(P[hm])
    for i,(C,w,hh,p) in enumerate(curves(sex,G)):
        kd=i%3 if i<6 else 1; c=line(C,300)-cc
        for _ in range(3): j=hm[kt.query(c,k=4)[1]]; v=P[j].mean(1); nn=unit(N[j].mean(1)); c=c+nn*((v-c)*nn).sum(1)[:,None]
        for _ in range(12): c[1:-1]=(c[:-2]+2*c[1:-1]+c[2:])/4
        c=c+nn*.1; x=np.linspace(0,1,len(C)); t=np.linspace(0,1,300); o.append((KT(c),np.interp(t,x,w)*(.80,.62,.60)[kd],np.interp(t,x,hh)*(.55,.62,.30)[kd],np.r_[0,np.cumsum(np.linalg.norm(np.diff(c,axis=0),axis=1))],(3.1,2.2,3.)[kd]*(.8 if sex=='f' else 1)))
    return o
def brow(Bd,Pb,G,cc,sex):
    P=Pb*100; Q=P+cc; from lib import vnorm; N=vnorm(Pb,Bd.T); m=np.where(G['near']&~G['ins'])[0]; h=np.zeros(len(P)); n_=np.stack([Bd.smooth(N[:,i],3) for i in range(3)],1); n_=unit(n_)
    for C,w,hh,p in curves(sex,G):
        c=line(C,300); d,j=KT(c).query(Q[m]); t=j/299.; x=np.linspace(0,1,len(C)); r=d/np.interp(t,x,w); h[m]=np.maximum(h[m],np.interp(t,x,hh)*np.clip(1-r**p,0,1)**1.25)
    h*=ss(.98,1.22,np.where(G['near'],G['er'],9)); g=.7*h+.3*Bd.smooth(h,1); g=(g+g[G['m']])/2 if len(G['m'])==len(g) else g; f_=np.clip(-n_[:,1],0,1)*ss(.3,1.5,g); dr=unit(n_+np.array([0,-.55,-.10])*f_[:,None]); return Pb+dr*(g/100)[:,None]
