"""The fitted orcs as the shapes the game wears: assets/mh_races/<sex>_orc_<part>.target.gz (mh_races.py loads them: "fitted"). Each head and body is what was
measured off the pictures, less the plain body and less the build every orc has (RaceArt.h). SEX=m python3 export.py"""
import glob,gzip,os,sys,numpy as np,lab as L,ref,head as h,kinds as K,carry as C,body as Y,express as E
import mh_builds,seat
S=L.S; s=ref.SEX; B=L.base(s); names=[f'{s}{i}' for i in range(4 if s=='m' else 5)]; OUT=L.R+'assets/mh_races/'
FIT=[C.carry(np.load(f'face_{n}.npy'),B) for n in names]; P=[seat.seat(p) for p in FIT]; use=K.build(s,**K.USUAL[s]); D=[p-B-use for p in P]; 
for b,v in L.H.joint_verts.items():      # the builds' own points say nothing of the skeleton: it moves by BodyBuild.h's numbers and the race's reach
    if b in seat.G:
        g=seat.grp(b); sg=1 if b.endswith('_l') else -1
        for d in D: d[v]=seat.G[b]-seat.a[b]-[sg*(seat.ARM if g in('arm','hand') else seat.LEG if g in('leg','foot') else 0),0,0]
mean=sum(D)/len(D)
import head_only; ONLY=head_only.share(B,B[np.r_[C.ids('helper-l-eye'),C.ids('helper-r-eye')]].mean(0))[:,None]      # a face moves nothing of the body
def spread(w):
    "a weight of the skin's on every point: what is no skin takes the nearest skin's"
    o=np.zeros(L.NV); o[:S]=w; o[S:]=w[C.KT(B[:S]).query(B[S:])[1]]; return o
J=L.joints(B); st=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
# the head: from the neck up, nothing of it on the shoulders
fade=st(J['neck_01'][2],J['head'][2],B[:,2]); fade=np.where(abs(B[:,0])>.16,0,fade)
ear=spread(np.clip(L.H.smooth(h.EARS.astype(float)[:,None],2)[:,0]*1.0,0,1)*h.EARS)
root=np.zeros((L.NV,3))
for sg in(1,-1):
    e=h.EARS&(B[:S,0]*sg>0); ring=np.unique(L.H.edges[(e[L.H.edges[:,0]])&~e[L.H.edges[:,1]],1]); root+=np.where((B[:,0]*sg>0)[:,None],mean[ring].mean(0),0)
ears=(mean-root)*(ear*fade)[:,None]; headd=mean*fade[:,None]-ears; body=mean*(1-fade)[:,None]
def limb(w,joint):
    "what the hand (or foot) is by itself: the body carries it along by its joint"
    o=np.zeros((L.NV,3)); 
    for sg,sd in((1,'_l'),(-1,'_r')): m=body[L.H.joint_verts[joint+sd]].mean(0); o+=((body-m)*(w*(B[:,0]*sg>0))[:,None])
    return o
hw=np.zeros(L.NV); hw=L.W[:,[i for i,b in enumerate(L.BN) if b.startswith(('hand','thumb','index','middle','ring','pinky'))]].sum(1); hw[S:]=spread(hw[:S])[S:]
fw=L.W[:,[i for i,b in enumerate(L.BN) if b.startswith(('foot','ball'))]].sum(1); fw[S:]=spread(fw[:S])[S:]
for sd in('_l','_r'):
    for b,v in L.H.joint_verts.items():
        if b.endswith(sd) and b.startswith(('hand','thumb','index','middle','ring','pinky')): hw[v]=1
        if b.endswith(sd) and b.startswith(('foot','ball')): fw[v]=1
hands,feet=limb(hw,'hand'),limb(fw,'foot'); body=body-hands-feet
parts=dict(head=headd,body=body,hands=hands,feet=feet,ears=ears); parts.update({f'face{i}':(d-mean)*ONLY for i,d in enumerate(D)}); 
for i,p in enumerate(P): b=np.zeros((L.NV,3)); b[:S]=E.shut(p); parts[f'blink{i}']=b
err=max(np.abs(sum(parts[k] for k in('head','body','hands','feet','ears'))+parts[f'face{i}']-d)[:S].max() for i,d in enumerate(D)); print('off by at most mm',round(err*1000,2),[ (np.abs(sum(parts[k] for k in('head','body','hands','feet','ears'))+parts[f'face{i}']-d)[:S].max(1)>.002).sum() for i,d in enumerate(D)]); print(seat.REACH)
for f in glob.glob(OUT+f'{s}_orc_*.target.gz'): os.remove(f)
for n,d in parts.items():
    u=mh_builds.units(d); at=np.nonzero(np.abs(u).max(1)>(2e-3 if n[:5]!='blink' else 5e-4))[0]
    with gzip.GzipFile(OUT+f'{s}_orc_{n}.target.gz','wb',mtime=0) as f: f.write(('# Rim3D race shape, tools/races/orc/export.py\n'+''.join('%d %.4g %.4g %.4g\n'%(i,*u[i]) for i in at)).encode())
    print(n,len(at),'up to cm',round(np.linalg.norm(d,axis=1).max()*100,1),os.path.getsize(OUT+f'{s}_orc_{n}.target.gz')//1024,'KB')
