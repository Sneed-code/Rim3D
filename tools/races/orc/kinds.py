"""The game's own build sliders (BodyBuild.h bodyMorphs) on the fitted orc: lean, stocky, fat, giant. SEX=m python3 kinds.py out.png"""
import sys,numpy as np,lab as L,ref
B=L.B; S=L.S
u=lambda v:min(max(v,0),1)
USUAL=dict(m=dict(weight=.15,muscle=1.38,frame=.8),f=dict(weight=.1,muscle=.87,frame=.5))      # RaceArt.h's orc row
# on top of the usual orc: what a person's own sliders are
KINDS=dict(lean=dict(weight=-.75,muscle=-.55,frame=-.6,height=1.01),stocky=dict(weight=.70,muscle=.22,frame=.2,height=.91,belly=.4),fat=dict(weight=1.45,muscle=-.35,frame=.2,height=.99,belly=.8,upper=.3),giant=dict(weight=.40,muscle=.40,frame=.2,height=1.13))
KINDSF=dict(lean=dict(weight=-.75,muscle=-.40,frame=-.7,height=1.02),stocky=dict(weight=.45,muscle=.35,frame=.3,height=.93,hips=.2),fat=dict(weight=1.35,muscle=-.2,frame=.3,height=.98,belly=.3,hips=.6),giant=dict(weight=.25,muscle=.60,frame=.5,height=1.12))
_t={}
def T(sex,n):
    if (sex,n) not in _t:
        m={'Heavy':('weight',1.),'Thin':('weight',0.),'Muscular':('muscle',1.),'Soft':('muscle',0.)}
        file=dict(Obese='obese',FatBelly='fat_belly',FatHips='fat_hips',FatUpper='fat_upper',Massive='massive',MuscleTorso='muscle_torso',MuscleArms='muscle_arms',MuscleLegs='muscle_legs',Petite='petite',BigBoned='bigboned')
        d=np.zeros((L.NV,3)); mac={'Obese':('weight',1.),'Massive':('muscle',1.)}.get(n) or m.get(n)
        if mac: d+=B.metres(L.H.macro(**{**B.BASE[sex],mac[0]:mac[1]})-L.H.macro(**B.BASE[sex]))
        if n in file: d+=L.asset('mh_builds',f'{sex}_{file[n]}')
        _t[sex,n]=d
    return _t[sex,n]
def placed(w,a): s=.5*u((a+.6)/1.6) if a<=1 else .5+.5*u(a-1); return w*s*(1 if w>=0 else .6)
def morphs(weight=0,muscle=0,frame=0,belly=0,hips=0,upper=0,**k):
    ob=u(weight-1)*(1-.25*u(muscle-1)); ma=u(muscle-1)*(1-.15*u(weight-1))
    return dict(Heavy=u(weight) if weight<=1 else 1-u(weight-1),Thin=u(-weight),Obese=ob,FatBelly=placed(belly,weight),FatHips=placed(hips,weight),FatUpper=placed(upper,weight),Muscular=u(muscle) if muscle<=1 else 1-u(muscle-1),Soft=u(-muscle),Massive=ma,Petite=u(-frame),BigBoned=u(frame))
def build(sex,**k): return sum(T(sex,n)*w for n,w in morphs(**k).items() if w)
def person(sex,P,kind):
    k=dict((KINDS if sex=='m' else KINDSF)[kind]) if kind else dict(height=1.); us=USUAL[sex]; own={**us}
    for a in us: own[a]=min(max(us[a]+k.pop(a,0),-1),1 if a=='frame' else 2)
    h=k.pop('height'); d=build(sex,**own,**k)-build(sex,**us); return P+d,h,own|k
if __name__=='__main__':
    from PIL import Image
    s=ref.SEX; P=np.load('orc1.npy' if s=='m' else 'bodyf.npy'); J=[]; 
    names=[None]+list(KINDS)
    for i,n in enumerate(names):
        q,h,own=person(s,P,n); t=ref.turns(q); w=max(own['weight'],0)
        q,_=L.pose(q,t); q=q[:S]; z=q[:,2].min(); q=(q-[0,0,z])*h+[0,0,z]
        for v in('front','side'): J.append(dict(p=q,view=v,out=f'/tmp/c/k{i}{v[0]}.png',centre=(0,0) if v=='front' else (0,0),scale=300,size=(420,640),sub=1))
    L.clay(J); o=Image.new('RGB',(420*5,1280),'white')
    for i in range(5):
        for r,v in enumerate('fs'): o.paste(Image.open(f'/tmp/c/k{i}{v}.png').convert('RGB'),(420*i,640*r))
    o.save(sys.argv[1])
