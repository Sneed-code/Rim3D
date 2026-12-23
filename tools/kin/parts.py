"""The kin's own art for the game (docs/design/kin.md): the coat as masks on the pawn's own skin sheet (so its colours stay
sliders), and locks of fur that know which bit of skin they grow from. Run after shapes.py: adds the locks to its files and writes
T_Kin<Kin>Coat.png (R spots or dark guard hairs, G rosette filling or warm patches, B pale, A face marks) and T_Kin<Kin>Fur_<sex>.png
(RG which way the fur lies on the sheet, B how bare, A whose colour bare skin has: 1 the skin's, .5 the nose's, 0 nostrils and mouth)."""
from body import *
from PIL import Image
def raster(uv,ls,size):
    "for every texel the triangle under it and its weights; the borders spread a few texels out"
    s=np.r_[0,np.cumsum(ls)]; tr=np.array([(a,a+i,a+i+1) for a,b in zip(s[:-1],s[1:]) for i in range(1,b-a-1)]); q=uv[tr]*[size,size]; q[...,1]=size-q[...,1]
    fine=(q.max(1)-q.min(1)).max(1)<.12*size; tr,q=tr[fine],q[fine]   # a few faces are stretched right across the sheet
    own=np.full((size,size),-1,'i4'); B=np.zeros((size,size,3),'f4')
    for k,t in enumerate(q):
        lo=np.maximum(np.floor(t.min(0)-1).astype(int),0); hi=np.minimum(np.ceil(t.max(0)+1).astype(int),size-1); x,y=np.meshgrid(np.arange(lo[0],hi[0]+1)+.5,np.arange(lo[1],hi[1]+1)+.5)
        d=(t[1,0]-t[0,0])*(t[2,1]-t[0,1])-(t[2,0]-t[0,0])*(t[1,1]-t[0,1])
        if abs(d)<1e-9: continue
        u=((x-t[0,0])*(t[2,1]-t[0,1])-(t[2,0]-t[0,0])*(y-t[0,1]))/d; v=((t[1,0]-t[0,0])*(y-t[0,1])-(x-t[0,0])*(t[1,1]-t[0,1]))/d; m=(u>-.02)&(v>-.02)&(u+v<1.02); Y_,X_=np.nonzero(m); Y_+=lo[1]; X_+=lo[0]
        own[Y_,X_]=k; B[Y_,X_]=np.stack([1-u[m]-v[m],u[m],v[m]],1)
    return tr,own,B
def spread(im,mask,n=6):
    im=im.copy(); mask=mask.copy()
    for _ in range(n):
        for ax,sh in((0,1),(0,-1),(1,1),(1,-1)):
            m2=np.roll(mask,sh,ax); a=np.roll(im,sh,ax); f=m2&~mask; im[f]=a[f]; mask|=f
    return im
def bake(sex,size=2048):
    A=kin(sex,dict(panther='leopard',wolf='grey',fox='red')[KIN],n=10,p={},probe=True); D=A['G']['D']; uv=D['body_uv'].astype(float); lv=D['body_lv']; tr,own,B=raster(uv,D['body_ls'],size); on=own>=0; t=lv[tr[own[on]]]; b=B[on]; g=lambda q:(q[t]*(b[...,None] if q.ndim>1 else b)).sum(1)
    Q=g(A['P0']); C=A['P0'][A['ci']]; out=np.zeros((size,size,4),'f4')
    one=lambda **k:dict(dict(base=(0,0,0),spot=(0,0,0),fill=(0,0,0),pale=(0,0,0),mark=(0,0,0),warm=(0,0,0),skin=(0,0,0),nose=(0,0,0)),**k)
    pale,dark=g(A['pale']),g(A['dark'])
    if KIN=='panther':
        c=paint(Q,C,A['size'],one(spot=(1,0,0),fill=(0,1,0),pattern='rosette'),np.random.default_rng(1),A['solid'],np.zeros(len(Q))); out[on]=np.c_[c[:,:2],pale,dark]
    elif KIN=='fox':      # the stockings are dark hairs, the stripe from eye to nose a mark of its own
        hz=g(A['hz']); warm=np.exp(-((np.sin(Q[:,2]*.21+Q[:,0]*.13)+np.cos(Q[:,1]*.19))/1.1)**2)*(1-pale)*.6; out[on]=np.c_[np.clip(ss(.12,.62,dark)*1.1*(1-hz),0,1),warm,pale,dark*hz]
    else:
        warm=np.exp(-((np.sin(Q[:,2]*.21+Q[:,0]*.13)+np.cos(Q[:,1]*.19))/1.1)**2)*(1-pale)*.6; out[on]=np.c_[np.clip(.12+.80*dark-.10*pale,0,1),warm,pale,dark]
    # the way the fur lies, in the sheet's own directions
    P=A['P0'][lv[tr]]; q=uv[tr]; e1,e2=P[:,1]-P[:,0],P[:,2]-P[:,0]; u1,u2=q[:,1]-q[:,0],q[:,2]-q[:,0]; det=u1[:,0]*u2[:,1]-u2[:,0]*u1[:,1]; det=np.where(np.abs(det)<1e-12,1e-12,det); Tn=(e1*u2[:,1:]-e2*u1[:,1:])/det[:,None]; Bn=(e2*u1[:,:1]-e1*u2[:,:1])/det[:,None]
    d=unit(g(A['d'])); k=own[on]; f=np.c_[(d*unit(Tn[k])).sum(1),(d*unit(Bn[k])).sum(1)]; f/=np.maximum(np.linalg.norm(f,axis=1,keepdims=True),1e-6); fur=np.zeros((size,size,4),'f4'); fur[...,:2]=.5; lid_=lidedge(A['G']); bare=np.maximum.reduce([g(A['bare']),g(A['pad']),g(lid_)]); G=A['G']; V=G['V']; hm=G['near']; nm=A['Fh']['nose']*hm; vis=G['vis']; inn=(vis<.10)&(np.abs(V[:,0])<4)&(V[:,2]<-4.6)&hm; ns=np.maximum(np.clip(G['nostril']*1.6,0,1),(vis<.12)*(nm>.2))*hm; ns=np.maximum(ns,inn*.9)
    # A: whose colour bare skin has: 1 the skin's, .5 the nose's, 0 nostrils and the inside of the mouth
    fur[on]=np.c_[f*.5+.5,bare,np.clip(g((1-.5*nm)*(1-ns)*(1-lid_)+.14*lid_),0,1)]
    return A,spread(out,on),spread(fur,on)
def locks(A,sex,n,rng):
    """tufts where the coat is long enough to stand off the skin: 5 points each, the skin under the root, how wide"""
    G,P,T=A['G'],A['P0'],A['T']; L=A['L']; long=ss(.75,1.5,L)*(A['bare']<.4)*(G['V'][:,2]>-30); t=T[long[T].min(1)>.03]; F=dict(L=L*1.08,d=A['d'],N=A['N'],bare=1-long,lift=A['lift']+.06); C,Lr,k,b=grow_fur(P,t,F,n,rng,pts=5,clump=.7,rough=.22); C=C-(A['N'][t[k]]*b[...,None]).sum(1)[:,None]*.05; return C,t[k],b,Lr
def tail_locks(P,F,d,N,L,x,n,rng):
    t=tri(F); C,Lr,k,b=grow_fur(P,t,dict(L=L,d=d,N=N,bare=np.zeros(len(P)),lift=np.interp(x,[0,.15,.45,.75,.92,1],[.10,.50,.90,.62,.25,.05]) if KIN=='wolf' else np.interp(x,[0,.15,.45,.78,.93,1],[.10,.55,.85,.75,.30,.05]) if KIN=='fox' else np.full(len(P),.16)),n,rng,pts=5,clump=.6,rough=.2); return C,t[k],b,Lr
if __name__=='__main__':
    folder=sys.argv[1]; rng=np.random.default_rng(11)
    for s_ in('CreatorFemale','CreatorMale'):
        A,coat,fur=bake(s_); w=s_=='CreatorFemale'; K=KIN.capitalize()
        if w: Image.fromarray((coat.clip(0,1)*255).astype('u1')).save(f'{folder}/T_Kin{K}Coat.png')
        Image.fromarray((fur.clip(0,1)*255).astype('u1')).save(f'{folder}/T_Kin{K}Fur_{s_}.png')
        Z=dict(np.load(f'{folder}/kin_{KIN}_{s_}.npz')); C,ti,b,Lr=locks(A,s_,7400 if w else 10400,rng)
        # the root's place on the skin sheet, for the coat's own colour there
        D=A['G']['D']; vu=np.zeros((len(D['body_co']),2)); vu[D['body_lv']]=D['body_uv']; q=vu[ti]; ok=(q.max(1)-q.min(1)).max(1)<.08; C,ti,b,Lr,q=C[ok],ti[ok],b[ok],Lr[ok],q[ok]
        Z.update(lock=(C/100).astype('f4'),lock_tri=ti.astype('i4'),lock_bary=b.astype('f4'),lock_uv=(q*b[...,None]).sum(1).astype('f4'),lock_len=(Lr/100).astype('f4'))
        # tail: rings along the pawn's own tail bones, drawn out to this kin's length
        h=[A['bh'][x] for x in A['bh'] if x.startswith('tail_')]; end=D['bt'][list(D['bones']).index('tail_07')]*100; J_=np.vstack(h+[end]); cu=np.r_[0,np.cumsum(np.linalg.norm(np.diff(J_,axis=0),axis=1))]; ln={'panther':92 if w else 96,'wolf':52 if w else 56,'fox':76 if w else 82}[KIN]
        n_=48; m=14; x=np.linspace(0,1,n_); at=x*ln; pc=np.stack([np.interp(np.minimum(at,cu[-1]),cu,J_[:,a]) for a in range(3)],1); over=np.maximum(at-cu[-1],0)[:,None]; pc+=over*unit(J_[-1]-J_[-2])
        for _ in range(12): pc[1:-1]=.5*pc[1:-1]+.25*(pc[2:]+pc[:-2])
        d=unit(np.gradient(pc,axis=0)); r=np.interp(x,[0,.12,.8,1],[1.5,1.35,.9,.5] if KIN!='panther' else [2.1,1.8,1.55,1.2])*(1 if w else 1.15)*np.sqrt(np.clip(1-np.clip((x-.965)/.036,0,1)**2,0,1)); sd=unit(np.cross(d,[0,0,1.])); up=np.cross(sd,d); an=np.linspace(0,2*np.pi,m,endpoint=False); ring=(np.cos(an)[None,:,None]*sd[:,None]+np.sin(an)[None,:,None]*up[:,None]); TP=(pc[:,None]+ring*np.maximum(r,.02)[:,None,None]).reshape(-1,3); TF=[[i*m+j,i*m+(j+1)%m,(i+1)*m+(j+1)%m,(i+1)*m+j] for i in range(n_-1) for j in range(m)]
        tl=np.repeat(x,m); L=np.interp(tl,[0,.1,.6,.95,1],[1.4,4.5,9.5,8.0,6.0] if KIN=='wolf' else [1.4,6.0,11.0,10.5,7.0] if KIN=='fox' else [.6,.8,1.1,1.3,1.2]); C,ti,b,Lr=tail_locks(TP,TF,np.repeat(d,m,0),ring.reshape(-1,3),L,tl,3000 if KIN=='wolf' else 3800 if KIN=='fox' else 2600,rng)
        Z.update(tail=(TP/100).astype('f4'),tail_f=np.array(TF),tail_t=tl.astype('f4'),tail_len=ln/100,tail_lock=(C/100).astype('f4'),tail_lock_tri=ti,tail_lock_bary=b.astype('f4'),tail_bones=(J_/100).astype('f4'))
        # the ears' own fur: short outside, pale wisps inside
        Q,EF,out,vv,aa,up,can_=[A['EAR'][k_] for k_ in('Q','F','out','v','a','up','canal')]; et=tri(EF); en=vnorm(Q,et); en*=np.where((en[:,1]>0)==(out>.5),1,-1)[:,None]; e=unit(np.ones((len(Q),1))*up); e=unit(e-(e*en).sum(1)[:,None]*en); inw=unit(e*.7+unit(np.array([-.35,-.35,.9]))*.6)
        a1=grow_fur(Q,et,dict(L=.5-.1*vv,d=e,N=en,bare=np.where((out>.5)&(A['EAR']['front']<.5),0,1.),lift=.1*np.ones(len(Q))),420,rng,pts=5); a2=grow_fur(Q,et,dict(L=(1.3+2.2*np.abs(aa)**2*(1-vv))*(1-.72*vv),d=inw,N=en,bare=np.where((out<.5)&(A['EAR']['front']<.5),np.maximum(np.clip(.36-.62*np.abs(aa)-.15*(1-vv),0,.45),ss(.15,.5,can_)),1.),lift=.3*np.ones(len(Q))),900,rng,pts=5,clump=.6)
        Z.update(ear_lock=(np.vstack([a1[0],a2[0]])/100+A['G']['c']).astype('f4'),ear_lock_wisp=np.r_[np.zeros(len(a1[0])),np.ones(len(a2[0]))].astype('f4'))
        np.savez_compressed(f'{folder}/kin_{KIN}_{s_}.npz',**Z); print(KIN,s_,'locks',len(Z['lock']),len(Z['tail_lock']),len(Z['ear_lock']))
