"""The painted hide as the game reads it (RaceMaterials.h), one of each for a sex and for every head and tone: assets/mh_races/T_RaceOrc<F|M>.png (how far to
the dark, the blood and the pale colour; the shade in creases) and T_RaceOrc<F|M>Relief.png (its own normal map, green down). SEX=f python3 bake.py [look.png]"""
import sys,numpy as np,lab as L,ref,hide as H,faces as F
from scipy.spatial import cKDTree
from PIL import Image
W=ref.SEX=='f'; OUT=L.R+'assets/mh_races/'; s=H.sheet()
SKIN=np.array((.48,.455,.215)); DARK=SKIN*[.44,.44,.36]; PALE=np.minimum(SKIN*1.28+[.07,.065,.075],1); BLOOD=np.array((1.28,.76,.66))      # RaceArt.h, tools/races/skin.py
TONE=(tuple(SKIN),tuple(SKIN*[.52,.52,.45]),tuple(PALE))
lin=lambda c:np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
def model(r,g,b):
    S,D,P=map(lin,(SKIN,DARK,PALE)); c=S+(P-S)*(b*.85)[:,None]; c=c+(D-c)*(r*.90)[:,None]; return c*(1+(BLOOD-1)*g[:,None])
if W:
    import wohide as M; M.TONE['f0']=TONE; f=H.Fig(s,np.load('face_f0.npy')); o=M.O.Head(s,np.load('face_f0.npy'),'f0'); o.head=M.step(float(ref.fz(268)),float(ref.fz(252)),o.p[:,2]); m=M.make(s,f,o,'f0',cover=False,brows=0.,mus=.5)
else:
    import orchide as M; f=H.Fig(s,np.load('face_m0.npy')); o=M.Head(s,np.load('bare_m0.npy')); m=M.make(s,f,o,TONE,(),brows=0.,cover=False,mus=.4)      # the lines between muscles come from the game's own muscle map, as far as a build shows them
C=lin(np.clip(m['C'],0,1)); n=26; a=np.linspace(0,1,n); r,g,b=(x.ravel() for x in np.meshgrid(a,a,a,indexing='ij')); k=r*b<.12; r,g,b=r[k],g[k],b[k]; T=np.sqrt(model(r,g,b)); d,i=cKDTree(T).query(np.sqrt(C),k=4,workers=-1); w=1/np.maximum(d,1e-3)**2; w/=w.sum(1,keepdims=True); R,G,B=((x[i]*w).sum(1) for x in(r,g,b)); A=.5+(np.clip(m['shade'],.5,1.2)-1)/1.5
e=np.abs(np.sqrt(model(R,G,B))-np.sqrt(C)).mean(1); print('colour off by (0..1): mean',round(e.mean(),4),'99 of 100 under',round(np.percentile(e,99),3),'means',[round(x.mean(),3) for x in(R,G,B,A)])
lv=np.array([63,31,63,63.]); im=(np.round(np.clip(s.paint(np.stack([R,G,B,A],1).astype('f4')),0,1)*lv)/lv*255+.5).astype('u1'); X='F' if W else 'M'; Image.fromarray(im,'RGBA').save(OUT+f'T_RaceOrc{X}.png',compress_level=9)
N=H.normalmap(s,f,m['h']); N[~s.have]=(.5,.5,1); q=N[...,:2]; from scipy.ndimage import distance_transform_edt as E; j=E(~s.have,return_distances=False,return_indices=True); N=N[j[0],j[1]]; N[...,2]=1; Image.fromarray((np.round(N*127)/127*255+.5).astype('u1'),'RGB').save(OUT+f'T_RaceOrc{X}Relief.png',compress_level=9)
import os; print([os.path.getsize(OUT+f'T_RaceOrc{X}{y}.png')//1024 for y in('','Relief')],'KB')
