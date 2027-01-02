"""muscles under the hide: each one a long swelling on its limb; where two meet a real furrow is left. Plus stouter forearms and wrists, calm elbows, more of the body's own form.
Angles round a limb: 0 front, +90 inner side, -90 outer side, 180 back. cm, bind pose"""
import numpy as np
from lib import *
#        where, how far along, angle, half length, half width (degrees), height
LIMB=dict(
 upperarm=[(.16,-88,.34,40,.9),(.12,-25,.34,34,1.3),(.12,-152,.34,36,1.3),(.44,2,.36,50,1.0),(.52,150,.40,38,1.4),(.50,-140,.38,36,1.5),(.76,-70,.24,26,.8)],
 lowerarm=[(.20,-50,.36,44,1.7),(.24,48,.38,46,1.6),(.28,-142,.42,42,1.5),(.30,140,.40,40,1.3),(.72,-95,.26,26,.5),(.72,30,.26,26,.5)],
 thigh=[(.42,0,.44,27,1.7),(.50,-52,.46,33,1.9),(.80,40,.21,32,1.9),(.28,72,.34,40,1.0),(.52,-142,.42,30,1.7),(.52,150,.42,32,1.6),(.30,-98,.34,24,.9)],
 calf=[(.25,140,.27,40,1.6),(.28,-142,.29,40,1.6),(.34,-22,.38,22,1.1),(.55,98,.34,22,.8),(.55,-95,.34,22,.9),(.10,10,.10,30,.9)])
def limb(p,a,b,sg):
    u=unit(b-a); L=np.linalg.norm(b-a); v=p-a; s=v@u; r=v-s[:,None]*u; e1=np.array([0,-1.,0]); e1=unit(e1-(e1@u)*u); e2=np.cross(u,e1); return s/L,np.degrees(np.arctan2((r@e2)*sg,r@e1)),np.linalg.norm(r,axis=1),L,r
def muscles(Bd,Pb,sex):
    p=Pb*100; V=Bd.p*100; n=len(p); g=lambda *a:Bd.ix(*a); B=lambda b:Bd.B[b]*100; k=1. if sex=='m' else .68; z1=B('thigh_l')[2]; zn=B('neck_01')[2]; f=(V[:,2]-z1)/(zn-z1); trunk=np.clip(g('spine','clavicle'),0,1)
    soft=np.exp(-((V[:,2]-z1)/9)**2)*(np.abs(V[:,0])<9)       # nothing here touches the middle of the hips
    br=Bd.grp('breast') if sex=='f' else 0*f; own=np.clip(g('spine','clavicle','upperarm','lowerarm','thigh','calf'),0,1)*(1-soft)*(1-np.clip(br*2,0,1))
    lo=np.stack([Bd.smooth(p[:,i],26) for i in range(3)],1); p=p+np.clip((p-lo)*(.35 if sex=='m' else .2),-1.3,1.3)*own[:,None]      # more of what is there
    for sd,sg in(('_l',1),('_r',-1)):      # calm elbows, stouter forearms
        e=B('lowerarm'+sd); m=np.exp(-(np.linalg.norm(V-e,axis=1)/6.)**4)
        for _ in range(16): p=p+(.5*m)[:,None]*(Bd.Wd@p-p)
        s,_,_,_,r=limb(p,e,B('hand'+sd),sg); w=g('lowerarm','hand')*(V[:,0]*sg>0); t=np.interp(s,[-.1,.1,.35,.75,1.,1.12,1.3],[0,.34,.58,.54,.38,.20,0] if sex=='m' else [0,.50,.86,.82,.52,.24,0]); p=p+r*(t*np.clip(w*1.3,0,1))[:,None]
        for b_,c_,x_,y_ in(('upperarm','lowerarm',[.55,.8,1.,1.1],[0,.10,.20,0]),('lowerarm','hand',[-.1,0,.12,.35],[0,.20,.14,0])): s,_,_,_,r=limb(p,B(b_+sd),B(c_+sd),sg); p=p+r*(np.interp(s,x_,y_,0,0)*(1 if sex=='m' else .8)*np.clip(g('upperarm','lowerarm')*(V[:,0]*sg>0),0,1))[:,None]      # no thin elbow
        s,_,_,_,r=limb(p,B('calf'+sd),B('foot'+sd),sg); w=g('calf','foot')*(V[:,0]*sg>0); t=np.interp(s,[0,.28,.5,.75,.92,1.02,1.15],[0,-.16,-.10,-.08,0,0,0])*(1 if sex=='m' else .75); p=p+r*(t*np.clip(w*1.3,0,1))[:,None]      # stouter ankles
        if sex=='f': s,_,_,_,r=limb(p,B('upperarm'+sd),B('lowerarm'+sd),sg); p=p+r*(np.interp(s,[0,.15,.45,.8,1.],[0,.34,.50,.40,0],0,0)*np.clip(g('upperarm')*(V[:,0]*sg>0),0,1))[:,None]
    b_=ss(.42,.66,f)*ss(1.02,.86,f)*trunk*(1-np.clip(br*2,0,1)); p[:,0]*=1+b_*(.13 if sex=='m' else .03)      # a broader chest
    N=vnorm(p,Bd.T); h=np.zeros(n)
    for bone,M in LIMB.items():
        nx={'upperarm':'lowerarm','lowerarm':'hand','thigh':'calf','calf':'foot'}[bone]
        for sd,sg in(('_l',1),('_r',-1)):
            s,th,R,L,_=limb(p,B(bone+sd),B(nx+sd),sg); w=np.clip(g(bone+sd)*1.15,0,1) if bone+sd in MAIN else 0; b=np.zeros(n)
            for s0,a0,ls,wa,hh in M: d=(th-a0+180)%360-180; q=((s-s0)/ls)**2+(d/wa)**2; b=np.maximum(b,hh*np.sqrt(np.clip(1-q,0,1)))
            h+=(b-.55)*w*(1-soft)
    # trunk: breast muscles with a fold under them, ribs' finger muscles, belly rows, broad back, shoulder blades, two cords along the spine
    x=np.abs(V[:,0]); z=f; fr=ss(.1,-.35,N[:,1]); bk=ss(-.1,.35,N[:,1]); el=lambda x0,z0,rx,rz,hh,tilt=0.: hh*np.sqrt(np.clip(1-(((x-x0)+tilt*(z-z0)*50)/rx)**2-((z-z0)/rz)**2,0,1))
    F=np.zeros(n); 
    if sex=='m': F=np.maximum(F,3.5*np.clip(1-(np.abs(x-10.6)/11.)**3.2-(np.abs(z-.715)/.165)**2.8,0,1)**.55*(.62+.38*ss(.3,4.5,x)))
    for i,zz in enumerate((.485,.375,.265)): F=np.maximum(F,el(4.3,zz,4.6,.066,1.5))
    for i,zz in enumerate((.52,.45,.38)): F=np.maximum(F,el(14.2-i*.6,zz,3.4,.042,1.8,.35))
    F=np.maximum(F,el(12.2,.28,4.2,.17,1.)); K=np.zeros(n)
    for q_ in((9.5,.62,8.,.24,1.1,.25),(9.,.80,6.5,.10,1.7,-.2),(3.4,.90,5.5,.16,1.3,-.25),(3.4,.30,3.4,.30,1.0,0),(15.,.78,4.5,.085,1.3,0),(9.5,.27,5.,.14,.9,.2)): K=np.maximum(K,el(*q_))
    cr=np.exp(-((z-(.715-.165*np.clip(1-(np.abs(x-10.6)/11.)**3.2,0,1)**.357-.020))/.022)**2)*ss(2.,5.,x)*ss(21,16,x)*(.7 if sex=='m' else 0); F=F*(1-np.clip(cr,0,1)*.9)-cr; h+=((F-.6)*fr*(1 if sex=="m" else .5)+(K-.6)*bk)*trunk*(1-soft)*(1-np.clip(br*2,0,1)); h=Bd.smooth(h,1,.35); p=p+N*(h*k)[:,None]
    for sd in('_l','_r'):
        m=np.exp(-(np.linalg.norm(V-B('lowerarm'+sd),axis=1)/12.)**4)
        for _ in range(70): p=p+(.5*m)[:,None]*(Bd.Wd@p-p)
        for b_,c_,x_,y_ in(('upperarm','lowerarm',[.55,.8,1.,1.1],[0,.10,.16,0]),('lowerarm','hand',[-.1,0,.2,.45,.7],[0,.16,.24,.18,0])): s,_,_,_,r=limb(p,B(b_+sd),B(c_+sd),1 if sd=='_l' else -1); p=p+r*(np.interp(s,x_,y_,0,0)*(1 if sex=='m' else .9)*np.clip(g('upperarm','lowerarm')*(V[:,0]*(1 if sd=='_l' else -1)>0),0,1))[:,None]
    for sd,sg in(('_l',1),('_r',-1)):      # the fold in front of and under the arm stays calm
        c=B('upperarm'+sd)+np.array([-.5*sg,-4.,-6.]); m=np.exp(-(((V-c)/[6.5,7.5,8.])**2).sum(1)**1.5)*(1-np.clip(br*2,0,1))
        for _ in range(60): p=p+(.5*m)[:,None]*(Bd.Wd@p-p)
    if sex=='m':      # no collar where the neck stands on the shoulders
        n_=B('neck_01'); m=np.exp(-((V[:,2]-n_[2]-1)/6.)**4)*np.clip(g('spine','clavicle','neck'),0,1)*ss(4,8,np.abs(V[:,0]))
        for _ in range(60): p=p+(.5*m)[:,None]*(Bd.Wd@p-p)
    w=np.clip(g('hand','thumb','index','middle','ring','pinky'),0,1); N=vnorm(p,Bd.T); p=p+N*(w*(.48 if sex=='m' else .22))[:,None]      # fuller hands
    for sd,sg in(('_l',1),('_r',-1)):
        side=V[:,0]*sg>0; J=B('foot'+sd)      # one line from the calf into a broad ankle
        s,_,_,_,r=limb(p,B('calf'+sd),J,sg); w=np.clip(g('calf','foot')*1.2,0,1)*side; m=w*ss(.50,.72,s)*ss(1.28,1.10,s)
        for _ in range(90): p=p+(.5*m)[:,None]*(Bd.Wd@p-p)
        s,_,_,_,r=limb(p,B('calf'+sd),J,sg); R=np.linalg.norm(r,axis=1); tg=np.interp(s,[.6,.85,1.,1.15],[0,7.4,8.1,8.9] if sex=='m' else [0,5.0,5.5,6.2]); k_=w*ss(.66,.84,s)*ss(1.16,.98,s)*ss(13,9,R); u=r/np.maximum(R,1e-6)[:,None]; gp=np.clip(tg-R,0,4)*k_; gp=Bd.smooth(gp,5); p=p+u*gp[:,None]
        zf=p[w>.3][:,2].min(); m=w*ss(.86,1.0,s)*ss(4.5,7.5,p[:,2]-zf)
        for _ in range(45): p=p+(.5*m)[:,None]*(Bd.Wd@p-p)
        s,_,_,_,r=limb(p,B('lowerarm'+sd),B('hand'+sd),sg); w=np.clip(g('lowerarm','hand')*1.2,0,1)*side; p=p+r*(np.interp(s,[.7,.9,1.02,1.2],[0,.16,.20,0],0,0)*w*(1 if sex=='m' else .6))[:,None]
        n_=B('neck_01'); a_=B('upperarm'+sd); c=n_+(a_-n_)*.52; d=(V-c)/[7.5,7.,7.]; q=np.exp(-(d**2).sum(1))*np.clip(g('spine','clavicle','neck','upperarm'),0,1)*ss(0,.6,N[:,2]); p=p+np.array([.25*sg,.1,1.])*(q*(3.4 if sex=='m' else 1.))[:,None]      # the neck's muscle slopes down to the shoulder
    return p/100
