import numpy as np
for L in('CreatorMale','CreatorFemale'):
    R=np.load(f'out/kin_draconid_{L}.npz'); D=np.load(L+'.npz'); B=D['body_co'].astype(float); f=B.copy()
    for k in('KinHead','KinBody','KinHands','KinFeet'): f[R[k+'_i']]+=R[k+'_d']
    s=np.r_[0,np.cumsum(D['body_ls'])]; v=D['body_lv']; T=np.array([(v[a],v[a+i],v[a+i+1]) for a,b in zip(s[:-1],s[1:]) for i in range(1,b-a-1)]); g=D['body_g']; dom=g[D['body_w'].argmax(1)]
    cr=lambda p:np.cross(p[T[:,1]]-p[T[:,0]],p[T[:,2]]-p[T[:,0]]); a,b=cr(B),cr(f); r=np.linalg.norm(b,axis=1)/np.linalg.norm(a,axis=1); fl=(a*b).sum(1)<0
    z=D['bh'][list(D['bones']).index('thigh_l')][2]
    for nm,m in(('tiny',r<.12),('huge',r>6),('turned over',fl)):
        bo=dom[T[:,0]]; u,c=np.unique(bo[m],return_counts=True); print(L,nm,m.sum(),dict(zip(u.tolist(),c.tolist())))
    m=(dom[T[:,0]]=='pelvis')&((r<.15)|(r>6)|fl); c=B[T[m]].mean(1)*100; print(np.c_[c[:,0],c[:,1],c[:,2]-z*100,r[m],fl[m]].round(2)[:26])
