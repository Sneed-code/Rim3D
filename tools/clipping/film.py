"""Before and after, side by side: blender -b -P film.py -- [still] [names]; pictures go to PAIR_WORK/clipfilm, enc.sh-style joining by ffmpeg."""
import os, sys
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from beasts import *
from pairs import Two,MOT,clip
import rend as R, bpy
OUT=WORK+'/clipfilm'; RATE=15
# name, what, bodies, from second, seconds, camera from and to (beside the body), lens
SEG=[('trex','jaw','man',.1,1.8,(-3.3,-2.2,.3),(.1,.45,0),64),('ride','ride','man',0.,2.2,(-2.3,-1.7,.6),(0,-.25,-.02),70),('bigride','ride','giantobese',0.,2.2,(-2.5,-1.9,.6),(0,-.25,-.02),66),('argue','Argue','bigman+smallwoman',1.2,1.8,(-.3,-3.6,.35),(0,0,.0),62),
     ('hug','Hug','man+woman',1.,2.8,(-.5,-3.3,.3),(0,0,.12),76),('sit','CampfireSit','bigman',1.,2.2,(-1.3,-2.4,.9),(-.05,-.15,-.05),78),
     ('bighug','Hug','giantobese+smallwoman',1.,2.8,(-.5,-3.8,.3),(0,0,.12),70),('bigsofa','Cuddle','giantobese+smallwoman',1.,2.8,(-.6,-3.6,.5),(0,0,.1),70),('stretch','WakeUpStretch','giantobese',.5,2.8,(-.7,-2.6,.6),(0,0,.45),78)]
def run(what,bodies):
    if what=='jaw': a,_,_,_,k=jaw(bodies); return [who(bodies)],[([p],[q]) for _,p,q in k]
    if what=='ride': a,_,_,_,k=ride(bodies,'Trot',3.); return [who(bodies)],[([p],[q]) for _,p,q in k]
    if '+' in bodies:
        B=[who(x) for x in bodies.split('+')]; S=[person(b) for b in B]; w=Two(what,*B,fps=FPS,**(dict(seat=.42) if what=='Cuddle' else {})); last=None; out=[]
        for i in range(int(min(clip(MOT[what]['clip']).L/30/MOT[what].get('rate',1),8)*FPS)):
            P=[s.pose(q[1],q[2]) for s,q in zip(S,w.at_(i/FPS))]; L_=last or [s.tubes(p) for s,p in zip(S,P)]; Q=[S[k].step(P[k],L_[1-k],.5,dt=1/FPS,trunk=[int(x<0) for x in S[1-k].limb])[0] for k in(0,1)]; last=[s.tubes(q) for s,q in zip(S,Q)]; out.append((P,Q))
        return B,out
    b=who(bodies); s=person(b); return [b],[([s.pose(D_,X)],[s.step(s.pose(D_,X),dt=1/FPS)[0]]) for D_,X in frames(b,what)]
def beast(path,action):
    n=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=path); arm=[o for o in bpy.data.objects if o.type=='ARMATURE' and o not in n][0]
    for t in arm.animation_data.nla_tracks: t.mute=True
    x=[q for q in bpy.data.actions if q.name.startswith(action)][0]; arm.animation_data.action=x; arm.animation_data.action_slot=x.slots[0]; return (x.frame_range[1]-x.frame_range[0])
if __name__=='__main__':
    W=sys.argv[sys.argv.index('--')+1:]; still=W[0]=='still'; W=W[1:] if still else W; os.makedirs(OUT,exist_ok=True)
    for name,what,bodies,t0,secs,eye,to,lens in SEG:
        if W and name not in W: continue
        B,K=run(what,bodies); R.start(560,600,8); R.room(5); F=[R.Fig(b) for b in B]; long=0
        if what=='jaw': beast(MODELS+'/TRex.glb','AttackGrab'); at0=float(np.load(WORK+'/../rex/fly.npz')['t0'])
        if what=='ride': long=beast(MODELS+'/AkhalTekeCoat.glb','Trot')
        fps=bpy.context.scene.render.fps; mid=None
        for i in([int(x) for x in os.environ.get('AT',str(int(secs*RATE)//2)).split(',')] if still else range(int(secs*RATE))):
            k=int((t0+i/RATE)*FPS)
            if k>=len(K): break
            if what in('jaw','ride'): f=(at0+k/FPS)*fps if what=='jaw' else (k/FPS*fps)%long; bpy.context.scene.frame_set(int(f),subframe=f-int(f))
            c=np.mean([p[I['spine_01'],:3] for p in K[k][0]],0); mid=c if mid is None or what=='jaw' else mid*.8+c*.2; R.cam(tuple(mid+eye),tuple(mid+to),lens)
            for side,poses in enumerate(K[k]):
                if str(side) not in os.environ.get('SIDES','01'): continue  # (before stays as it was when only the rule changed)
                for g,p in zip(F,poses): g.set(*Solid.back(p))
                R.shot(f'{OUT}/{"st_" if still else ""}{name}_{i:03d}_{side}.jpg')
