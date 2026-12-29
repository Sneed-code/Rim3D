"heads n... with hide, eyes, tusks (and hair) beside the sheet: python3 show4.py m0 m1"
import sys,os,subprocess,json,numpy as np,lab as L,ref,extras as X,faces as F,fitface as FF,show
TUSK=dict(m0=dict(line=[(50,304,132),(70,328,140),(90,300,148),(77,262,150)],small=[(40,309,118),(47,304,119),(48,297,121),(46,287,123)],r=.0085,rs=.0042),
 m1=dict(line=[(60,303,534),(108,354,548),(130,290,562),(93,242,560)],small=[(55,305,527),(65,303,528),(67,292,531),(64,280,533)],r=.0130,rs=.0052,ivory=(.56,.38,.20),root=(.26,.13,.05)),
 m2=dict(line=[(40,310,974),(53,324,982),(60,300,986),(53,269,986)],small=None,r=.0068,ivory=(.62,.50,.30),root=(.34,.20,.09)),
 m3=dict(line=[(44,293,1383),(61,306,1390),(70,282,1394),(62,256,1393)],small=None,r=.0092,ivory=(.58,.49,.30),root=(.30,.19,.09)))
def uneven(P,n,much=float(os.environ.get('UNEVEN',1))):
    import mh_uneven as U
    f=f'/tmp/uneven_{ref.SEX}.npz'
    if not os.path.exists(f): np.savez(f,**U.shapes(L.H,ref.SEX))
    z=np.load(f); w=U.roll({'m0':3,'m1':8,'m2':12,'m3':21,'f0':5,'f1':14,'f2':23,'f3':31,'f4':44}[n],much); print(n,{k:round(v,2) for k,v in w.items()}); return P+sum(z[k]*v for k,v in w.items())
def one(n,hair=True):
    t=TUSK.get(n,{}); f=F.Face(n); W=ref.SEX=='f'
    for k in('line','small'):
        if t.get(k) and len(t[k])==4: a=np.array(t[k][0]); t[k]=[tuple(a+[-2,17,13])]+t[k]
    P=uneven(np.load(f'face_{n}.npy'),n); q,_=L.pose(P,ref.turns(P)); parts=[*X.eyes(q,None,iris=(.62,.27,.03),ir_=.43,pupil=.17),X.pieces(q,None)] if W else [*X.eyes(q,None,iris=(.62,.25,.03),ir_=.43,pupil=.16),X.pieces(q,None),X.tusks(at=f.p,**TUSK[n])]; d={}
    if hair and os.path.exists(f'hair_{n}.npz'): z=np.load(f'hair_{n}.npz',allow_pickle=True); d={k:z[k] for k in z.files if k.startswith('hair')}; parts+=[x.item() for k,x in z.items() if k.startswith('part')]
    if W: lh,lr=X.lashes(q); d.update(hair19=lh,hairr19=lr,haircol19=np.array([.006,.005,.004]))
    np.savez(f'/tmp/s_{n}.npz',p=q[:L.S],faces=L.H.faces,uv=L.H.uv[L.H.uv_faces].reshape(-1,2),parts=len(parts),**{f'part{i}':np.array(v,dtype=object) for i,v in enumerate(parts)},**d)
    if os.environ.get('CLOSE'):
        w,h,mm=[float(x) for x in os.environ['CLOSE'].split(',')]; e=(q[13365]+q[13377])/2; yaw=float(os.environ.get('YAW',0)); x=0 if w>900 and not yaw else e[0]; vs=[dict(view=(yaw,0),centre=(x*np.cos(np.radians(yaw))+e[1]*np.sin(np.radians(yaw))*-1*0,e[2]),scale=w/(mm/1000),size=(w,h),out=os.environ.get('OUT',f'/tmp/close_{n}.png'))]; show.render(f's_{n}',vs,tex=f'/tmp/tex_{n}',samples=int(os.environ.get('SPP',48)),lights=[((-.75,.75,.95),40),((.85,.35,.6),14),((.4,.9,-.9),12)],sky=.26); return
    vs=[{**{k:v for k,v in j.items() if k not in('p','sub')},'k':float(os.environ.get('RES',1))} for j in FF.jobs(q,f,n)]; show.render(f's_{n}',vs,tex=f'/tmp/tex_{n}',samples=int(os.environ.get('SPP',16)),**({'lights':[((-1.3,.35,.25),46),((.9,.2,-.6),5)],'sky':.12} if os.environ.get('LIGHT')=='side' else {'lights':[((-.95,.85,.75),44),((.95,.25,.45),9),((.5,.9,-.9),16)],'sky':.24})); OUT='s' if os.environ.get('LIGHT')=='side' else 't'; FF.sheet(f,n,f'{OUT}_{n}.png')
if __name__=='__main__':
    for n in sys.argv[1:]: one(n)
