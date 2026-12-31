"""The plain head from behind and the side: KIN=x python3 backclay.py"""
from body import *
for sex in('CreatorFemale','CreatorMale'):
    G=settle(design(sex)); t='bc_%s_%s'%(KIN,sex[7]); Y=G['Y']; Ff=[q for q in G['F'] if G['near'][q].all()]; a=np.empty(len(Ff),object); a[:]=[tuple(map(int,x)) for x in Ff]
    m=(np.abs(G['V'][:,0])<.15)&G['near']&(G['V'][:,1]>4); o=np.argsort(-Y[m][:,2]); print(sex,Y[m][o][:,1:][::2].round(1).tolist())
    np.savez(t+'_s.npz',body_v=Y/100,body_f=a); json.dump(dict(npz=t+'_s.npz',meshes=dict(body=dict(col=(.4,.38,.36),rough=.55,sub=2)),views=dict(b=[160,8],s=[100,0]),at=[0,.05,-.03],dist=.95,out=t,res=[450,450],spp=12,light=.5,sky=.5,exp=.2),open(t+'.json','w'))
