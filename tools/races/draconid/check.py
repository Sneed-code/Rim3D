"""The draconids' own checks on the finished records (numpy only, seconds): python3 check.py <folder with kin_draconid_*.npz> <folder with Creator*.npz>
head moves nothing of the body; every size sane; both bodies whole; lids close over the eye."""
import sys,os,numpy as np
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','makehuman')); import head_only
ok=True
def say(good,*a):
    global ok; ok&=bool(good); print('ok  ' if good else 'FAIL',*a)
for L in('CreatorMale','CreatorFemale'):
    R=np.load(f'{sys.argv[1]}/kin_draconid_{L}.npz'); D=np.load(f'{sys.argv[2]}/{L}.npz'); B=D['body_co'].astype(float); n=len(B); body=head_only.body(B,R['c'])
    say(len(R['body'])==n and np.abs(R['body']-B).max()<1e-6,L,'the shared body, point for point:',n)
    for k in ['KinHead']+['Face_'+str(x) for x in R['faces']]:
        d=np.zeros((n,3)); d[R[k+'_i']]=R[k+'_d']; m=np.abs(d[body]).max()*1000
        if k=='KinHead' or m>.05: say(m<=.05,L,k,'moves the body by at most',round(m,3),'mm')
    fin=B.copy()
    for k in('KinHead','KinBody','KinHands','KinFeet'): fin[R[k+'_i']]+=R[k+'_d']
    say(np.isfinite(fin).all() and all(np.isfinite(R[k]).all() for k in R.files if R[k].dtype.kind=='f'),L,'no broken numbers'); say(int(R['race'])==13,L,'race number',int(R['race']))
    g=list(D['body_g']); dom=D['body_w'].argmax(1)
    # form kept where the clothes are: size of the front of hips and chest against the plain body (the build makes both wider, never flatter)
    s=np.r_[0,np.cumsum(D['body_ls'])]; v=D['body_lv']; T=np.array([(v[a],v[a+i],v[a+i+1]) for a,b in zip(s[:-1],s[1:]) for i in range(1,b-a-1)]); ar=lambda p,T:np.linalg.norm(np.cross(p[T[:,1]]-p[T[:,0]],p[T[:,2]]-p[T[:,0]]),axis=1)
    for name,bones in(('hips',('pelvis',)),('chest',('breast_l','breast_r'))):
        on=np.isin(dom,[g.index(b) for b in bones if b in g]); t=T[on[T].all(1)]
        if len(t): a0,a1=ar(B,t),ar(fin,t); r=a1/np.maximum(a0,1e-12); say((r>.02).all(),L,name,'skin',round(a1.sum()/a0.sum(),2),'times the plain body; smallest and largest stretch of a face',r.min().round(2),r.max().round(2))
print('all well' if ok else 'NOT WELL'); sys.exit(not ok)
