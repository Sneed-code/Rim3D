"""body + head, posed as on the sheet"""
from fit1 import *
import pickle
HEAD=dict(m=1.37,f=1.16)
def whole(sex):
    Bd=Body(sex); z=np.load(f'w/b_{sex}.npz'); G=pickle.load(open(f'w/G_{Bd.name}.pkl','rb')); P=z['P']+(G['Y']-G['V'])/100.; S={**SIZE[sex],'head':HEAD[sex]}; q,Am=Bd.pose(P,turns(Bd,A[sex]),S,long=LONG[sex]); return Bd,G,P,q,Am,S
if __name__=='__main__':
    s=sys.argv[1]; Bd,G,P,q,_,_=whole(s); overlay(Bd,q,views(Bd,q),f'w/s1_{s}.jpg',col=briefs(Bd,q)); qclay.sheet([qclay.shot(q,Bd.T,(0,0,q[:,2].min()+1.),y,8,2.2,700,col=briefs(Bd,q)) for y in(40,140,-90)],3,f'w/t1_{s}.jpg')
