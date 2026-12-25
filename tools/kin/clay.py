"""Clay heads, rounded as the game's near mesh is, next to the real animal: python3 clay.py out.png"""
import sys,json,os; from body import *
def go(tag,scan=True):
    S={};views=dict(front=[0,0],q=[38,5],side=[88,0]); 
    def one(n,parts):
        A={}
        for k,(v,f,c) in parts.items():
            A[k+'_v']=np.asarray(v,'f4'); a=np.empty(len(f),object); a[:]=[tuple(map(int,x)) for x in f]; A[k+'_f']=a
        np.savez(n+'_s.npz',**A); json.dump(dict(npz=n+'_s.npz',meshes={k:dict(col=p[2],rough=.55,sub=0 if k.startswith('s') or k.startswith('e') and k!='ears' else 2) for k,p in parts.items()},views=views,at=[0,.0,-.03],dist=.95,out=n,res=[560,560],spp=14,light=.35,sky=.5,exp=.2),open(n+'.json','w')); os.system('DN=1 blender -b --python furrend.py -- %s.json 2>&1 | grep -E "Error|line "'%n)
    if scan:
        Z=np.load(SRC+'skin.npz'); t=Z['t']; one('cl_'+KIN+'_scan',dict(scan=(Z['p'],t,(.4,.38,.36))))
    for sex in('CreatorFemale','CreatorMale'):
        G=settle(design(sex)); EAR,DENT,_=ear_of(G,sex=='CreatorFemale'); Y=over_eye(G,G['Y'])+DENT; Q,EF=EAR['Q'],EAR['F']; q2,f2=other(Q,EF)
        P=dict(body=(Y/100,[q for q in G['F'] if G['near'][q].all()],(.4,.38,.36)),ears=(Q/100,EF,(.4,.38,.36)),ears2=(q2/100,f2,(.4,.38,.36)))
        for i,(v,f,c) in enumerate(eyeballs(G)): P['eye%d'%i]=(v/100,f,(.7,.55,.1))
        one('cl_%s_%s'%(KIN,sex[7]),P)
go('',len(sys.argv)<2)
