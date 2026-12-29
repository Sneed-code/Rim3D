"the game's own tusks (parts_orc_m.npz with its moves) on the fitted heads: python3 gametusk.py m0 m1 (SEX=m; LONG=.. CHIP=1)"
import os,sys,numpy as np,lab as L,extras as X,show4,seat,carry as C,mh_races,mh_builds
S=L.S; d=np.load(L.R+'assets/mh_races/parts_orc_m.npz'); sh=mh_races.shapes(L.H,'orc','m'); B=L.base('m'); skin=B[:S]
from scipy.spatial import cKDTree
root=cKDTree(skin).query(d['root'])[1]; use=mh_races.usual(sh); tk=d['kind']==1; ends=np.cumsum(d['size'].astype(int)); FA=[tuple(int(i) for i in d['corner'][a-n:a]) for a,n in zip(ends,d['size'].astype(int))]; FA=[f for f in FA if tk[f[0]]]
import kinds as K
b=K.build('m',**K.USUAL['m'])
def game(n):
    i=int(n[1]); p=d['p']+use[root]+sh[f'face{i}'][root]+b[root]+d[f'move_Face{i}']+float(os.environ.get('LONG',0))*(d['move_TuskLeft']+d['move_TuskRight'])
    if os.environ.get('CHIP'): p=p+d[f'move_Chip{i}Left']
    q=C.carry(np.load(f'face_{n}.npy'),B); s=seat.seat(q); near=np.linalg.norm(B[:S]-B[root[tk][:1]].mean(0),axis=1)<.045; R,k,t=seat.sim(q[:S],s[:S],near.astype(float)); return dict(mat='tusk',p=(p-t)@np.linalg.inv((k*R).T),faces=FA,col=np.clip(d['col']*np.array([.52,.40,.25]),0,1),rough=.4,grain=900,coat=.1)
if __name__=='__main__':
    for n in sys.argv[1:]: g=game(n); X.tusks=lambda **k:g; show4.one(n)
