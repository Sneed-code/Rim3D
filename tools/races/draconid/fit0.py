from lib import *
def turns(Bd,a):
    """a: directions of the limbs as on the sheet"""
    T={}
    for s,g in(('_l',1),('_r',-1)):
        f=np.array([g,1,1]); J=Bd.B; d=lambda x,y:J[y+s]-J[x+s]
        T['clavicle'+s]=ax((0,1,0),a.get('clav',0)*g); ru=rot(d('upperarm','lowerarm'),np.array(a['up'])*f); rl=rot(ru@d('lowerarm','hand'),np.array(a['low'])*f)@ru; rh=ax((0,0,1),a.get('palm',0)*g)@rot(rl@(J['middle_01'+s]-J['hand'+s]),np.array(a['hand'])*f)@rl; T.update({'upperarm'+s:ru,'lowerarm'+s:rl,'hand'+s:rh})
        rt=rot(d('thigh','calf'),np.array(a['th'])*f); rt=ax(np.array(a['th'])*f,a.get('knee',0)*g)@rt; rc=rot(rt@d('calf','foot'),np.array(a['ca'])*f)@rt; T.update({'thigh'+s:rt,'calf'+s:rc,'foot'+s:ax((0,0,1),a['toe']*g)}); T['ball'+s]=T['foot'+s]
    for b,t in a.get('sp',{}).items(): T[b]=ax((1,0,0),t)
    return T
A=dict(m=dict(up=(.66,.03,-.75),low=(.38,-.30,-.88),hand=(.00,-.06,-1.),palm=20,th=(.17,-.01,-.40),ca=(.05,.06,-.40),toe=22,knee=12,clav=4,sp=dict(spine_03=-4,neck_01=8,head=-4)),
       f=dict(up=(.42,.03,-.90),low=(.36,-.22,-.90),hand=(.00,-.06,-1.),palm=20,th=(.10,-.02,-.40),ca=(.05,.05,-.40),toe=18,knee=12,clav=4,sp=dict(spine_03=-3,neck_01=8,head=-4)))
STAND=dict(m=dict(A['m'],th=(.085,-.01,-.40),ca=(.05,.06,-.40)),f=dict(A['f'],th=(.085,-.02,-.40)))
SIZE=dict(m={'hand_l':1.5,'hand_r':1.5,'foot_l':1.45,'foot_r':1.45,'head':1.18},f={'hand_l':1.42,'hand_r':1.42,'foot_l':1.4,'foot_r':1.4,'head':1.16})
LONG={k:{b+s:v for b in('upperarm','lowerarm') for s in('_l','_r')} for k,v in(('m',1.14),('f',1.04))}
def start(Bd):
    b=Bd.build
    if Bd.sex=='m': return Bd.p+Bd.key('Muscular')+.9*b('massive')+.8*b('muscle_torso')+.9*b('muscle_arms')+1.*b('muscle_legs')
    return Bd.p+.6*Bd.key('Muscular')+.5*b('muscle_arms')+.9*b('muscle_legs')
def views(Bd,q):
    z0=q[:,2].min(); h=q[(q[:,2]<z0+.06),1].max(); return [View(Bd.sex,v,h,z0) for v in('front','side','back')]
if __name__=='__main__':
    for sex in sys.argv[1:]:
        Bd=Body(sex); P=start(Bd); q,_=Bd.pose(P,turns(Bd,A[sex]),SIZE[sex]); overlay(Bd,q,views(Bd,q),f'w/s0_{sex}.jpg')
