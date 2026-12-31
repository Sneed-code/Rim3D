"the four body types with skin, hair and tusks: SEX=m python3 kindview.py out.jpg usual:m1 lean:m0 .."
import os,sys,numpy as np,lab as L,ref,extras as X,faces as F,show,show4,kinds as K,carry as C,subprocess
from PIL import Image
S=L.S; W=ref.SEX=='f'; B=L.base(ref.SEX); g=[]
import body as Y
def out(q,deg):
    "arms further from the body, as the game clears a wide flank (BodyPose.armClear)"
    if deg<=0: return q
    j=L.joints(q); o=q.copy()
    for s,n in((1,'upperarm_l'),(-1,'upperarm_r')):
        R=L.axis((0,1,0),-deg*s); w=np.zeros(len(q)); k=(q[:,0]*s>0); w[:S]=np.clip(Y.arm,0,1)*k[:S]; o+=((q-j[n])@R.T+j[n]-q)*w[:,None]
    return o
for a in sys.argv[2:]:
    kind,n=a.split(':'); f=F.Face(n); P=show4.uneven(np.load(f'face_{n}.npy'),n); q0,_=L.pose(P,ref.turns(P)); R,h,own=K.person(ref.SEX,P,None if kind=='usual' else kind); q,_=L.pose(R,ref.turns(R)); us=K.USUAL[ref.SEX]
    cl=lambda o:27*K.u(o['weight']-1)+20*K.u(o['muscle']-1); q=out(q,max(cl(own)-cl(us),0)*.5)
    head=np.nonzero(P[:S,2]>np.quantile(P[:S,2],.985))[0]; mv=(q[head]-q0[head]).mean(0); lip=np.nonzero(C.inner.RA.LIPS)[0]; ml=(q[lip]-q0[lip]).mean(0); z0=q[:S,2].min(); up=lambda p:(p-[0,0,z0])*h+[0,0,z0]
    parts=[X.eyes(q0,B)]+([] if W else [X.tusks(at=f.p,**show4.TUSK[n])]); parts[0]['p']=parts[0]['p']+(q[:S][C.inner.SETS[0][0]]-q0[:S][C.inner.SETS[0][0]]).mean(0)*[0,1,1]
    if not W: parts[1]['p']=parts[1]['p']+ml
    import os; z=np.load(f'hair_{n}.npz' if os.path.exists(f'hair_{n}.npz') else '/tmp/empty.npz',allow_pickle=True); d={k:z[k] for k in z.files if k.startswith('hair')}
    for x in [z[k].item() for k in z.files if k.startswith('part')]: x['p']=x['p']+mv; parts.append(x)
    for k in list(d):
        if d[k].ndim==3: d[k]=up(d[k]+mv).astype('f4')
    for x in parts: x['p']=up(x['p'])
    if W: zz=q0[:S,2]; u=np.clip((zz-.20)/.02,0,1)*np.clip((.42-zz)/.02,0,1)*(Y.arm<.2)*(q0[:S,1]<-.05); q=q.copy(); q[:S]+=(L.H.smooth(q[:S],10)-q[:S])*u[:,None]
    t=f'kv_{kind}_{n}'; np.savez(f'/tmp/{t}.npz',p=up(q[:S]),faces=L.H.faces,uv=L.H.uv[L.H.uv_faces].reshape(-1,2),parts=len(parts),**{f'part{i}':np.array(v,dtype=object) for i,v in enumerate(parts)},**d)
    show.render(t,[dict(view=v,centre=(0,.08),scale=420,size=(500,960),out=f'/tmp/{t}{i}.png') for i,v in enumerate(('front',(38,3)))],tex=f'/tmp/tex_{n}'+('fat' if kind=='fat' and os.path.exists(f'/tmp/tex_{n}fat') else ''),samples=8,lights=[((-.95,.85,.75),44),((.95,.25,.45),9),((.5,.9,-.9),16)],sky=.24); g+=[f'/tmp/{t}{i}.png' for i in(0,1)]
o=Image.new('RGB',(500*len(g),960),(205,205,205))
for i,x in enumerate(g): m=Image.open(x).convert('RGBA'); o.paste(m,(500*i,0),m)
o.save(sys.argv[1],quality=90)
