"our woman's (man's) head laid on the middle of 200 scanned real faces (ICT-FaceKit, MIT): SEX=f python3 meanface.py -> real_f.npy, metres moved from the plain body"
import sys,os,numpy as np,lab as L,ref
sys.path.insert(0,L.R+'tools/makehuman'); import people_faces as PF
kit=PF.Kit.__new__(PF.Kit); ob='ict/FaceXModel/generic_neutral_mesh.obj'
kit.rest=np.array([l.split()[1:4] for l in open(ob) if l[:2]=='v '],float); fc=[[int(t.split('/')[0])-1 for t in l.split()[1:]] for l in open(ob) if l[:2]=='f ']
kit.tris=np.array([(q[0],q[k],q[k+1]) for q in fc[:PF.KIT_SKIN_FACES] for k in range(1,len(q)-1)]); kit.eyes=np.array([kit.rest[a:b].mean(0) for a,b in PF.KIT_EYES])
B=L.base(ref.SEX); v=np.c_[B[:,0],B[:,2],-B[:,1]]*100
_,g=PF.base_mesh('mh/3dobjs/base.npz'); s=g['body']; t=np.vstack([s[:,[0,1,2]],s[:,[0,2,3]]]); t=t[(t[:,0]!=t[:,1])&(t[:,1]!=t[:,2])&(t[:,0]!=t[:,2])]; part={n:np.unique(f) for n,f in g.items()}
eyes=np.array([v[part['helper-l-eye']].mean(0),v[part['helper-r-eye']].mean(0)]); jaw=PF.read_target(L.R+'assets/mh_faceshapes/jawOpen.target',len(v))*10
fit=PF.Fit(kit,v,t,eyes,jaw)
tgt=(fit.scale*(fit.turn@kit.rest.T)).T; ours=v[fit.ids]; w=fit.wrapped; print('off',np.percentile(fit.off,[50,90,99,100]))
d=(w-ours)*fit.share[:,None]; D=np.zeros_like(B); D[fit.ids]=np.c_[d[:,0],-d[:,2],d[:,1]]/100; import solve as Q; D[:L.S]=Q.sym(D[:L.S]); np.save(f'real_{ref.SEX}.npy',D)
P=B+D; j=[dict(p=x,view=vv,out=f'/tmp/mf{i}{k}.png',centre=(0. if vv!='side' else float(B[L.S:][:, 1].min())*0+.02-.08,float(eyes[:,1].mean()/100-.03)),scale=2600,size=(600,640),sub=1) for i,x in enumerate((B,P)) for k,vv in enumerate(('front',(35,0),'side'))]; L.clay(j)
from PIL import Image; o=Image.new('RGB',(1800,1280),'white')
for i in range(2):
    for k in range(3): m=Image.open(f'/tmp/mf{i}{k}.png'); o.paste(m,(600*k,640*i),m)
o.save('/tmp/mf.png')
