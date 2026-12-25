"""Plain ears close up on every head, front, side and sneed's angle: KIN=x python3 earclay.py"""
import json,os; from body import *
from concurrent.futures import ThreadPoolExecutor
J=[]
for sex in('CreatorFemale','CreatorMale'):
    G=settle(design(sex)); e,DENT,H=ear_of(G,sex=='CreatorFemale'); Y=over_eye(G,G['Y'])+DENT; S={}; me={}; z=np.array([.4,.38,.36]); print(KIN,sex,'mouth',np.ptp(e['loop'],0).round(1),'axis',e['axis'].round(2),'deep',int((H==1).sum()),'snapped',int((H==.75).sum()))
    def one(k,v,f,c,sub): S[k+'_v']=np.asarray(v,'f4')/100; a=np.empty(len(f),object); a[:]=[tuple(dict.fromkeys(map(int,x))) for x in f]; S[k+'_f']=a; S[k+'_c']=np.asarray(c,'f4')*np.ones((len(v),1)); S[k+'_r']=np.full(len(v),.6); me[k]=dict(sub=sub)
    one('body',Y,[q for q in G['F'] if G['near'][q].all()],np.array([.45,.33,.18]),2); one('ear',e['Q'],e['F'],np.where(e['out'][:,None]>.5,[[.45,.36,.25]],[[.5,.33,.29]])*(1-.985*e['canal'][:,None]),1)
    t='ec_%s_%s'%(KIN,sex[7]); np.savez(t+'_s.npz',**S); at=list(map(float,e['mid']/100+[0,0,.015])); json.dump(dict(npz=t+'_s.npz',meshes=me,views=dict(f=[0,5],s=[70,6],n=[22,-4],t=[30,35]),at=at,dist=.42,out=t,res=[420,420],spp=10,light=.5,sky=.6,exp=.4),open(t+'.json','w')); J.append(t)
with ThreadPoolExecutor(2) as ex: list(ex.map(lambda t:os.system('DN=1 blender -b --python furrend.py -- %s.json 2>&1 | grep -E "Error:|line "'%t),J))
