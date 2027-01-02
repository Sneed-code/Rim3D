"""every slider on the finished heads: clay pictures, and how far points move"""
import sys,numpy as np,qclay; sys.path.insert(0,'/home/user/rim3d/tools/makehuman'); import mh_kin_faces as F
sex=sys.argv[1]; L='CreatorFemale' if sex=='f' else 'CreatorMale'; K=dict(np.load(f'out/kin_draconid_{L}.npz')); D=np.load(L+'.npz'); f=F.Face('draconid',K); print(sex,'eye',f.eye.round(1),'ball',round(f.ball,2),'nose',f.nose.round(1),'lip',round(f.lip,1),'chin',f.chin.round(1),'root',round(f.root,1))
B=K['body'].astype(float).copy()
for n in('KinHead','KinBody'): B[K[n+'_i']]+=K[n+'_d']
E=K['eyes']+K['eyes_d']; s=np.r_[0,np.cumsum(D['body_ls'])]; v=D['body_lv']; T=np.array([(v[a],v[a+i],v[a+i+1]) for a,b in zip(s[:-1],s[1:]) for i in range(1,b-a-1)]); z0=K['c'][2]-.30; T=T[(B[T,2]>z0).all(1)&(np.abs(B[T,0])<.25).all(1)]
s=np.r_[0,np.cumsum(D['eyes_ls'])]; v=D['eyes_lv']; TE=np.array([(v[a],v[a+i],v[a+i+1]) for a,b in zip(s[:-1],s[1:]) for i in range(1,b-a-1)]); hd=K['parts_bone']=='head'; TP=K['parts_t'][hd[K['parts_t']].all(1)]
def shot(mix,yaw):
    Q=[B.copy(),E.copy(),K['teeth'].astype(float).copy(),K['parts_p'].astype(float).copy()]; R=[q.copy() for q in Q]
    for k,w in mix.items():
        if k in F.SLIDERS:
            for a,b in zip(R,Q): a+=w*f.move(k,b)
        elif k=='Brows': R[0][K['BodySlide_Brows_i']]+=w*K['BodySlide_Brows_d']
        else: R[3]+=w*K['slide_'+k]
    o=np.cumsum([0]+[len(q) for q in Q]); C=np.vstack([np.full((len(q),3),c) for q,c in zip(Q,((.36,)*3,(.4,.22,.03),(.7,)*3,(.30,.24,.18)))]); return qclay.shot(np.vstack(R)*100-K['c']*100,np.vstack([T,TE+o[1],K['teeth_t']+o[2],TP+o[3]]),np.array([0,4,3.]),yaw,4,44,330,col=C)
rng=np.random.default_rng(4); S=[{}]+[{k:w} for k in('MuzzleLength','MuzzleWidth','MuzzleDepth','BrowRidge','Jaw','EyeSize') for w in(-1,1)][:9]+[{'HornLength':1,'HornThick':.6},{'HornLength':-1},{'Crest':1,'EarFins':1},{'Crest':-1,'EarFins':-1}]+[{**{k:rng.uniform(-.8,.8) for k in F.SLIDERS},**{k:rng.uniform(-.8,.8) for k in('HornLength','HornThick','Crest','EarFins','Brows')}} for _ in range(4)]
qclay.sheet([shot(m,48) for m in S],6,f'w/sl_{sex}.jpg')
for k in F.SLIDERS: print(k,round(np.abs(f.move(k,B)).max()*100,2),end='  ')
