"""Plain heads on the biggest and smallest builds, as the game adds them up."""
import sys,json,os; from body import *
from concurrent.futures import ThreadPoolExecutor
jobs=[]
for sex in('CreatorFemale','CreatorMale'):
    G=settle(design(sex)); EAR,DENT,_=ear_of(G,sex=='CreatorFemale'); Y=over_eye(G,G['Y'])+DENT; Q,EF=EAR['Q'],EAR['F']; D=G['D']; V0=D['body_co'].astype(float)*100; b=np.load('b_'+sex+'.npz'); g=list(D['body_g']); W=D['body_w']; bh={q:x*100 for q,x in zip(D['bones'],D['bh'])}; bu=paws.build(V0,W,g,bh,KIN,sex=='CreatorFemale')-V0; near=cKDTree(G['V'])
    for n in('none','obese','massive'):
        m=b[n]*100. if n in b else np.zeros_like(V0); P=Y+bu+m; S={}; me={}
        def one(k,v,f,c,sub): S[k+'_v']=np.asarray(v,'f4')/100; a=np.empty(len(f),object); a[:]=[tuple(map(int,x)) for x in f]; S[k+'_f']=a; me[k]=dict(col=c,rough=.55,sub=sub)
        one('body',P,[q for q in G['F'] if G['V'][list(q),2].min()>-21],(.4,.38,.36),1)
        # the ears go with the skin at their root
        for e,(q,f) in enumerate(((Q,EF),other(Q,EF))): root=q[EAR['out']*(EAR['v']<.25)>0].mean(0); i=cKDTree(Y).query(root,k=12)[1]; one('ear%d'%e,q+m[i].mean(0),f,(.4,.38,.36),0)
        for i,(v,f,c) in enumerate(eyeballs(G)): one('eye%d'%i,v,f,(.7,.55,.1),0)
        t=f'fc_{KIN}_{sex[7]}_{n}'; np.savez(t+'_s.npz',**S); json.dump(dict(npz=t+'_s.npz',meshes=me,views=dict(f=[0,0],q=[40,5]),at=[0,.03,-.04],dist=1.15,out=t,res=[420,420],spp=8,light=.35,sky=.5,exp=.2),open(t+'.json','w')); jobs.append(t)
with ThreadPoolExecutor(3) as ex: list(ex.map(lambda t:os.system('DN=1 blender -b --python furrend.py -- %s.json 2>&1 | grep -E "Error:|line "'%t),jobs))
