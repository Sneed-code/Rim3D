import os,numpy as np,lab as L
from PIL import Image
Z0=-.8181; SF=683.6; SS=535.; CF=440.; GF=1240.; GS=996.; HEEL=248.; YH=.066   # heel px in side view = y YH
SEX=os.environ.get('SEX','m'); NECKZ=(275,268)
if SEX=='f': SF=730.; SS=573.; CF=1055.; GF=1241.; GS=997.; HEEL=1031.; YH=.024; NECKZ=(300,292)
def fx(px): return (np.asarray(px,float)-CF)/SF
def fz(py): return Z0+(GF-np.asarray(py,float))/SF
def sy(px): return YH+(np.asarray(px,float)-HEEL)/SS
def sz(py): return Z0+(GS-np.asarray(py,float))/SS
def turns(p,arm=None):
    J=L.joints(p); T={}; t=arm or (dict(up=(.075,.01,-.279),low=(.035,-.12,-.24),hand=(-.01,-.06,-1.)) if SEX=='f' else None) or dict(up=(.058,.01,-.279),low=(.027,-.178,-.24),hand=(-.02,-.06,-1.))
    for s,sg in(('_l',1),('_r',-1)):
        f=np.array([sg,1,1]); a,b,c,d=(J[x+s] for x in('upperarm','lowerarm','hand','middle_01'))
        ru=L.rot(b-a,np.array(t['up'])*f); rl=L.rot(ru@(c-b),np.array(t['low'])*f)@ru; rh=L.rot(rl@(d-c),np.array(t['hand'])*f)@rl
        T['upperarm'+s]=ru; T['lowerarm'+s]=rl; T['hand'+s]=rh
        cl=L.axis((0,1,0),t.get('clav',0)*sg); T['clavicle'+s]=cl
    return T
REF=dict(front=('refF.png',(120,0,760,1254)),side=('refS.png',(60,0,330,1024)),back=('refS.png',(330,0,830,1024)))
if SEX=='f': REF=dict(front=('refF.png',(860,60,1254,1254)),side=('refS.png',(870,60,1080,1024)),back=('refS.png',(1140,60,1536,1024)))
BX=581. if SEX=='m' else 1337.  # back view centre
def job(p,view,out,sub=1):
    f,(a,b,c,d)=REF[view]; s=SF if view=='front' else SS; w,h=c-a,d-b; cx,cy=(a+c)/2,(b+d)/2
    cen=dict(front=lambda:(float(fx(cx)),float(fz(cy))),side=lambda:(float(sy(cx)),float(sz(cy))),back=lambda:((cx-BX)/SS,float(sz(cy))))[view]()
    return dict(p=p,view=view,out=out,centre=cen,scale=s,size=(w,h),sub=sub)
def sheet(p,out,sub=1,views=('front','side','back'),h=1000):
    L.clay([job(p,v,f'/tmp/v_{v}.png',sub) for v in views]); T=[]
    for v in views:
        f,box=REF[v]; r=Image.open(f).convert('RGB').crop(box); m=Image.open(f'/tmp/v_{v}.png').convert('RGBA'); w=Image.new('RGBA',m.size,(255,255,255,255)); w.alpha_composite(m); m=w.convert('RGB')
        T+=[r,m]
    T=[t.resize((int(t.width*h/t.height),h)) for t in T]; W=Image.new('RGB',(sum(t.width for t in T),h)); x=0
    for t in T: W.paste(t,(x,0)); x+=t.width
    W.save(out)
def start(k=1.0,extra=1.0):
    p=L.base('m'); a=lambda n:L.asset('mh_builds','m_'+n); import rules_before; L.MR.RACES['before']=rules_before.ORC; sh=L.MR.shapes(L.H,'before','m'); a=lambda n:L.asset('mh_builds','m_'+n)
    return p+L.muscular('m')+k*a('massive')+extra*(a('muscle_torso')+a('muscle_arms')+a('muscle_legs'))+.8*a('bigboned')+.15*L.heavy('m')+sh['hands']*1.3+sh['feet']
