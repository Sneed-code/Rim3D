"""The preview's people (the last four wear the game's builds), and a pair placed as the game did it before pair-motions.md."""
import json, math
from paths import REPO
from body import *
from pose import *
S=1.2
def P(h,g,w,m,cl,sh,hair,skin,hue=None,cup=.55,builds=None): return body(h,skin,hair,cl,sh,hue,builds=builds,gender=g,muscle=m,weight=w,height=.5 if g else .42,prop=.65,cup=cup)
_c={}
def who(k):
    if k in _c: return _c[k]
    f=dict(bigman=lambda:P(1.05,1.,.98,.75,['male_casualsuit04'],'shoes02','short04','young_lightskinned_male_diffuse2.png'),
     tallman=lambda:P(1.05,1.,.3,.55,['male_casualsuit06'],'shoes03','short02','young_darkskinned_male_diffuse.png'),
     man=lambda:P(1.0,1.,.5,.6,['male_worksuit01'],None,'short02','young_lightskinned_male_diffuse.png'),
     smallwoman=lambda:P(.88,0.,.25,.4,['female_casualsuit02'],None,'ponytail01','young_lightskinned_female_diffuse.png'),
     woman=lambda:P(.94,0.,.4,.5,['female_casualsuit01'],None,'bob01','young_darkskinned_female_diffuse.png'),
     bigwoman=lambda:P(.96,0.,1.,.45,['female_sportsuit01'],None,'bob02','young_lightskinned_female_diffuse3.png',cup=.8),
     giant=lambda:P(1.05,1.,.45,.55,['male_worksuit01'],None,'short02','young_lightskinned_male_diffuse.png',builds=dict(massive=1.,bigboned=.5)),
     giantobese=lambda:P(1.05,1.,.45,.55,['male_worksuit01'],None,'short02','young_lightskinned_male_diffuse.png',builds=dict(massive=.85,obese=.75)),
     obesewoman=lambda:P(.96,0.,.38,.45,['female_casualsuit01'],None,'bob01','young_darkskinned_female_diffuse.png',builds=dict(obese=1.)),
     fullwoman=lambda:P(.94,0.,.38,.45,['female_casualsuit01'],None,'bob01','young_darkskinned_female_diffuse.png',cup=1.,builds=dict(breasts_full=1.)))
    _c[k]=f[k](); return _c[k]
MOT={m['defName']:m for m in json.load(open(REPO+'/data/defs/Motions/Motions.json'))}
_cl={}
def clip(n):
    if n not in _cl: _cl[n]=Clip(n)
    return _cl[n]
def pair(m,a,b,t,apart=None,at=(0,0),line=0.,seat=None):
    """As the game does today. Returns [(body,D,X)]*2; the pair's line is +x turned by `line`."""
    d=MOT[m]; hs=(a['h']+b['h'])/2; ap=(d['apart']*hs if apart is None else apart)/2; out=[]
    for i,(bo,c,sgn,turn) in enumerate(((a,d['clip'],-1,d['leadTurn']),(b,d['partner'],1,d['partnerTurn']))):
        cl=clip(c); r=Retarget(bo,cl); f=t*30*d.get('rate',1); f=f%(cl.L-1) if m in('Chat','Cuddle','BackRubTable') else min(f,cl.L-1,d.get('to',99)*30)
        D,X=r.at(f); yaw=(math.pi/2 if sgn<0 else -math.pi/2)-math.radians(turn)+line; z=0
        if seat: z=seat+.10*bo['h']-X[I['pelvis']][2]
        if d.get('anchor')=='bed':  # placePairAt: the lying one's hips over the table (MassageTable, 0.82 m), the other along its left side
            z=.82+d.get('shift',[0,0,0])[2]+.10*bo['h']-X[I['pelvis']][2] if i else 0; al=0 if i else d.get('alongHead',0)*hs*d.get('side',1)
            D,X=place(D,X,(at[0]+sgn*ap,at[1]+al,z),yaw); out.append((bo,D,X)); continue
        D,X=place(D,X,(at[0]+sgn*ap*math.cos(line),at[1]+sgn*ap*math.sin(line),z),yaw); out.append((bo,D,X))
    return out
