"""The finished race as one file with bones that opens in any 3D program or engine: python3 rig.py m|f <folder with record.py's files> [colouring]
Draconid_<Man|Woman>.glb: the whole body, dressed in pieces of their own, eyes, teeth, tongue, hard parts, tail on 8 bones of its own, underwear as a
separate piece; face shapes, the 14 face sliders and the 6 of the hard parts as shape keys."""
import sys,os; sex,OUT=sys.argv[1],os.path.abspath(sys.argv[2]); CN=sys.argv[3] if len(sys.argv)>3 else('blue' if sex=='f' else 'red'); SH_=os.environ.get('SHEETS',OUT)
import numpy as np,bpy,figure,rend; from figure import *; from PIL import Image; from scipy.spatial import cKDTree
sys.path.insert(0,'/home/user/rim3d/tools/makehuman'); import mh_kin_faces as KF
L='CreatorFemale' if sex=='f' else 'CreatorMale'; R=np.load(f'{OUT}/kin_draconid_{L}.npz'); Bd,K,G,Pb,P,N,cc,tips,_,_=shape(sex); D=Bd.D; C=COL[CN]; fc=KF.Face('draconid',R)
q,Am=Bd.pose(Pb,{},K['S'],long=LONG[sex]); Mh=bone_mats(Bd); rig=lambda p,b:p@Mh[b][0].T+Mh[b][1]; HM=Mh['head'][0]; z0=q[:,2].min(); up=np.array([0,0,-z0]); print('height to the crown',round(float(q[:,2].max()-z0),3))
bpy.ops.wm.read_factory_settings(use_empty=True); SC=bpy.context.scene
# ---- bones
PARS=[(b,Bd.M[b][2]+up,PAR[b]) for b in MAIN]; TJ=[rig(p,'pelvis')+up for p in R['tail_bones'].astype(float)]; dt=TJ[-1]-TJ[-2]
arm=bpy.data.armatures.new('Skeleton'); ao=bpy.data.objects.new('Draconid',arm); SC.collection.objects.link(ao); bpy.context.view_layer.objects.active=ao; bpy.ops.object.mode_set(mode='EDIT'); pos={b:p for b,p,_ in PARS}
for b,p,pa in PARS:
    e=arm.edit_bones.new(b); e.head=p; kid=[pos[c] for c,_,x in PARS if x==b]; sd=b[-2:] if b[-2:] in('_l','_r') else ''; n=NEXT.get(b[:-2] if sd else b); t=pos.get(n+sd) if isinstance(n,str) and n+sd in pos else (kid[0] if len(kid)==1 else None); e.tail=t if t is not None and np.linalg.norm(t-p)>.005 else p+(unit(p-pos[pa])*.04 if pa else np.array([0,0,.08]))
for b,p,pa in PARS:
    if pa: arm.edit_bones[b].parent=arm.edit_bones[pa]
for i,p in enumerate(TJ): e=arm.edit_bones.new(f'tail_{i+1:02d}'); e.head=p; e.tail=TJ[i+1] if i<7 else p+dt*.9; e.parent=arm.edit_bones['pelvis' if i==0 else f'tail_{i:02d}']
bpy.ops.object.mode_set(mode='OBJECT'); TAILB=[f'tail_{i+1:02d}' for i in range(8)]
def img(path,data=False): i=bpy.data.images.load(path); i.colorspace_settings.name='Non-Color' if data else 'sRGB'; return i
def mat(name,col,rough,nor):
    m=bpy.data.materials.new(name); m.use_nodes=True; n=m.node_tree; b=n.nodes['Principled BSDF']
    for im,d,s in((col,0,'Base Color'),(rough,1,'Roughness')):
        t=n.nodes.new('ShaderNodeTexImage'); t.image=img(im,d)
        if d: sp=n.nodes.new('ShaderNodeSeparateColor'); n.links.new(t.outputs[0],sp.inputs[0]); n.links.new(sp.outputs['Green'],b.inputs[s])
        else: n.links.new(t.outputs[0],b.inputs[s])
    t=n.nodes.new('ShaderNodeTexImage'); t.image=img(nor,1); nm=n.nodes.new('ShaderNodeNormalMap'); n.links.new(t.outputs[0],nm.inputs['Color']); n.links.new(nm.outputs[0],b.inputs['Normal']); return m
def obj(name,p,faces,uv,m,w,keys={},vcol=None):
    me=bpy.data.meshes.new(name); me.from_pydata((p+up).tolist(),[],[list(map(int,f)) for f in faces]); me.shade_smooth(); me.materials.append(m); 
    if uv is not None: me.uv_layers.new(name='UVMap').data.foreach_set('uv',np.asarray(uv,'f4').ravel())
    if vcol is not None: a=me.color_attributes.new('Color','FLOAT_COLOR','POINT'); a.data.foreach_set('color',np.c_[vcol,np.ones(len(p))].astype('f4').ravel())
    o=bpy.data.objects.new(name,me); SC.collection.objects.link(o); o.parent=ao; o.modifiers.new('Skeleton','ARMATURE').object=ao
    for b,(i,x) in w.items():
        g=o.vertex_groups.new(name=b)
        for a,y in zip(i,x): g.add([int(a)],float(y),'REPLACE')
    if keys:
        o.shape_key_add(name='Basis')
        for k,d in keys.items():
            if np.abs(d).max()>2e-5: kb=o.shape_key_add(name=k,from_mix=False); kb.data.foreach_set('co',(p+up+d).astype('f4').ravel()); kb.value=0.
    return o
def groups(W,names,least=.004):
    out={}
    for j,b in enumerate(names):
        i=np.where(W[:,j]>least)[0]
        if len(i): out[b]=(i,W[i,j])
    return out
allof=lambda b,n:{b:(np.arange(n),np.ones(n))}
# ---- sheets of the hard parts: one cell a kind, across = round the part (mirrored, no seam), up = root to tip
kinds=list(R['parts_kinds']); PW,PH=512,1024; kd,al,ac,ff=R['parts_kind'],R['parts_al'],R['parts_ac'],R['parts_f']; cell={k:(i%4,i//4) for i,k in enumerate(kinds)}; mu=np.where(kd==kinds.index('ridge'),np.abs(ac),np.abs(ac*2-1)); pc=np.zeros((PH*2,PW*4,3)); pr=np.full((PH*2,PW*4),.4); pn=np.zeros((PH*2,PW*4,3)); pn[...]=(.5,.5,1)
SIZE=dict(horn=(9,46),spike=(5,9),web=(9,9),fin=(5,9),rib=(3,12),ridge=(3,16),claw=(5,8),tooth=(2,3))
for k in kinds:
    sel=kd==kinds.index(k); v,u=np.mgrid[0:PH,0:PW]; v=(PH-1-v)/(PH-1); u=u/(PW-1); bins=np.linspace(0,1,1025); bi=np.clip((al[sel]*1024).astype(int),0,1023); n=np.bincount(bi,minlength=1024); fb=np.interp(np.arange(1024),np.where(n>0)[0],(np.bincount(bi,ff[sel],1024)[n>0]/n[n>0])) if sel.any() else np.zeros(1024)
    a,b=SIZE[k]; X=np.c_[u.ravel()*a,v.ravel()*b,np.full(u.size,7.3*kinds.index(k))]; f=fb[np.clip((v.ravel()*1023).astype(int),0,1023)]; p=dict(kind=k,q=X/100,al=v.ravel(),ac=u.ravel(),f=f,t=None)
    _,_,col,ro=dress(p,C,sex); grain=noise(X*[9,1.1,1],1.0,11)*.6+noise(X*[2.2,2.2,1],2.0,12)*.4+noise(X*[20,20,1],1.,13)*.25      # fibres run root to tip
    col=col*(.80+.34*grain)[:,None]; h=(grain*.045+(f*.10 if k in('horn','ridge') else 0)).reshape(PH,PW); gy,gx=np.gradient(h); gx/=a/PW; gy/=-b/PH; nn=unit(np.c_[-np.clip(gx.ravel(),-1.5,1.5),-np.clip(gy.ravel(),-1.5,1.5),np.ones(u.size)]); i,j=cell[k]; s_=(slice((1-j)*PH,(2-j)*PH),slice(i*PW,(i+1)*PW))
    pc[s_]=col.reshape(PH,PW,3); pr[s_]=np.clip(ro+.22*(grain-.5),.12,.9).reshape(PH,PW); pn[s_]=(nn*.5+.5).reshape(PH,PW,3)
srgb=lambda x:np.where(x<.0031308,x*12.92,1.055*np.clip(x,0,None)**(1/2.4)-.055); sv=lambda a,n:Image.fromarray((np.clip(a,0,1)*255+.5).astype('u1')).save(n,quality=92); Q=f'{OUT}/T_KinDraconid_{L}_Parts'; sv(srgb(pc),f'{Q}_{CN}.jpg'); sv(np.dstack([pr*0+1,pr,pr*0]),Q+'_Rough.jpg'); sv(pn,Q+'_Normal.png')
S_=f'{SH_}/T_KinDraconid_{L}'; M_=dict(body=mat('DraconidSkin',f'{S_}_{CN}.jpg',S_+'_Rough.jpg',S_+'_Normal.png'),tail=mat('DraconidTail',f'{S_}_Tail_{CN}.jpg',S_+'_Tail_Rough.jpg',S_+'_Tail_Normal.png'),parts=mat('DraconidHorn',f'{Q}_{CN}.jpg',Q+'_Rough.jpg',Q+'_Normal.png'))
def plain(name,ro):
    m=bpy.data.materials.new(name); m.use_nodes=True; n=m.node_tree; a=n.nodes.new('ShaderNodeVertexColor'); a.layer_name='Color'; b=n.nodes['Principled BSDF']; n.links.new(a.outputs[0],b.inputs['Base Color']); b.inputs['Roughness'].default_value=ro; return m
# ---- pieces
def behind(v,cl):
    "1 for skin that lies behind cloth, a finger inside its hem; seen from the front for the front, from the back for the back"
    from collections import Counter; out=np.zeros(len(v))
    for a,f,_,_ in cl:
        nn=vnorm(a,f); E=Counter(tuple(sorted(e)) for t in f for e in((t[0],t[1]),(t[1],t[2]),(t[2],t[0]))); hem=np.array(sorted({i for e,c in E.items() if c==1 for i in e})); mid=a[:,1].mean()
        for sg in(-1,1):
            k=(nn[:,1]*sg>-.2); h=hem[nn[hem,1]*sg>-.35]; s_=(v[:,1]-mid)*sg>-.03; d=cKDTree(a[k][:,[0,2]]).query(v[:,[0,2]])[0]; e=cKDTree(a[h][:,[0,2]]).query(v[:,[0,2]])[0]; out=np.maximum(out,s_*(d<.006)*(e>np.where(Bd.W[:,MAIN.index('pelvis')]>.6,.003,.016)))
    return out
dk=list(D['body_keys']); sh_={}; B0=R['body'].astype(float); fin=Pb
for k in R['faces']:
    d=D['body_d'][dk.index('Face_AK_'+str(k))].astype(float).copy(); d[R[f'Face_{k}_i']]+=R[f'Face_{k}_d']; sh_['Face_'+str(k)]=d
brd=np.zeros_like(Pb); brd[R['BodySlide_Brows_i']]=R['BodySlide_Brows_d']
look={s:(lambda p,s=s:fc.move(s,p)) for s in KF.SLIDERS}; hw=np.clip(Bd.W[:,MAIN.index('head')]+Bd.W[:,MAIN.index('neck_01')],0,1)
for s in look: d=np.zeros_like(fin); i=R['KinHead_i']; d[i]=fc.move(s,fin[i]); sh_['Look_'+s]=d
ls=np.r_[0,np.cumsum(D['body_ls'])]; FB=[D['body_lv'][a:b] for a,b in zip(ls[:-1],ls[1:])]
q0=q.copy(); X,NX,tr,ti,bb=rend.refine(P,N,Bd.T,levels=2); Wx=(Bd.W[Bd.T[ti]]*bb[...,None]).sum(1); cl=cloth(Bd,sex,P,N,X,ti,bb,tr,Wx,NX)
wc=cover(Bd,sex,P,N,None); wc=wc*(P[:,2]>Bd.B['spine_02'][2]*100); nb=Bd.smooth((wc>.01).astype(float),4); tk=np.maximum(wc,np.clip(nb*3.,0,1)*(Bd.W[:,MAIN.index('head')]<.01)); q=q-np.einsum('vij,vj->vi',Am,N)*(.006*tk)[:,None]      # the skin under the top sits a few millimetres deeper in this viewing file
# the smooth outline: every face in four, no old point moves; what is under cloth stays out
Nq=vnorm(q,Bd.T); XS,_,trs,tis,bbs=rend.refine(q*100,Nq,Bd.T,levels=1); XS=XS/100; XB=XS.copy(); lin_=lambda a:(a[Bd.T[tis]]*bbs[...,None]).sum(1); assert len(trs)==4*len(Bd.T); src=np.arange(len(trs))//4; rp=lin_(Bd.p)
def bary(p,t):
    a,b,c=(Bd.p[t[:,i]] for i in range(3)); u,v,w=b-a,c-a,p-a; uu,vv,uv_,wu,wv=(u*u).sum(1),(v*v).sum(1),(u*v).sum(1),(w*u).sum(1),(w*v).sum(1); D_=np.maximum(uu*vv-uv_**2,1e-20); y=(vv*wu-uv_*wv)/D_; z=(uu*wv-uv_*wu)/D_; return np.c_[1-y-z,y,z]
s0=np.r_[0,np.cumsum(D['body_ls'])][:-1]; lt=np.array([(s_,s_+i,s_+i+1) for s_,n_ in zip(s0,D['body_ls']) for i in range(1,n_-1)]); assert (D['body_lv'][lt]==Bd.T).all()
uvT=D['body_uv'].astype(float)[lt]; bc=np.stack([bary(rp[trs[:,i]],Bd.T[src]) for i in range(3)],1); print('corner fit',np.abs(bc.min()),bc.max()); uvS=np.einsum('tij,tjk->tik',bc,uvT[src]); w2=lin_(wc[:,None])[:,0]; keep=np.ones(len(trs),bool)      # the whole body, nothing left out
HH=__import__('hide').Hide(sex,G,P,N,Bd.T,D); XP=lin_(P); NP=unit(lin_(N)); E_=np.r_[trs[:,[0,1]],trs[:,[1,2]],trs[:,[2,0]]]; hs_=np.zeros(len(XS)); 
for a_ in range(3):      # the big plates and scales stand out in the mesh itself: height as an even mean round each point
    for s_,b_ in((.25,None),(0.,None)): J_=(trs[:,a_],trs[:,(a_+1)%3],trs[:,(a_+2)%3]); Qm=XP[J_[0]]*(1-2*s_)+(XP[J_[1]]+XP[J_[2]])*s_; bq=bbs[J_[0]]; fq=HH.field(Qm,NP[J_[0]],tis[J_[0]],bq)['h']; hs_+=np.bincount(J_[0],fq,len(XS)); 
cnt_=np.bincount(trs.ravel(),minlength=len(XS))*2; hs_/=np.maximum(cnt_,1); hs_*=1-np.clip(lin_(Bd.W[:,[MAIN.index('head')]])[:,0]*1.0,0,1)*.0; NS=unit(vnorm(XS,trs)); XS=XS+NS*(hs_/100)[:,None]
body=obj('Body',XS,trs[keep],uvS[keep].reshape(-1,2),M_['body'],groups(lin_(Bd.W),MAIN),{**{k:lin_(np.einsum('vij,vj->vi',Am,d)) for k,d in sh_.items()},'Size_Brows':lin_(np.einsum('vij,vj->vi',Am,brd))})
body.data.normals_split_custom_set_from_vertices(NS.tolist())
hk=lambda p,extra={}:{**{'Look_'+s:fc.move(s,p)@HM.T for s in look},**extra}
e=R['eyes'].astype(float)+R['eyes_d']; el=np.r_[0,np.cumsum(D['eyes_ls'])]; col=None
ep=eyes(G); ev=[];ef=[];ec=[];n=0
for p in ep: ev.append((p['p']-cc)/100); ef.append(p['t']+n); ec.append(p['c']); n+=len(p['p'])
ev=np.vstack(ev); obj('Eyes',rig(ev,'head'),np.vstack(ef),None,plain('DraconidEye',.08),allof('head',n),hk(ev),np.vstack(ec))
te=R['teeth'].astype(float); obj('Teeth',rig(te,'head'),R['teeth_t'],None,plain('DraconidTeeth',.28),allof('head',len(te)),hk(te,{'Face_jawOpen':R['teeth_open']@HM.T}),R['teeth_c'])
to=R['tongue'].astype(float); obj('Tongue',rig(to,'head'),R['tongue_f'],None,plain('DraconidTongue',.3),allof('head',len(to)),hk(to,{'Face_jawOpen':R['tongue_open']@HM.T}),R['tongue_c'])
pp,bn,pt=R['parts_p'].astype(float),R['parts_bone'],R['parts_t']; out=np.zeros_like(pp); W={}; pk={}
for b in np.unique(bn):
    i=np.where(bn==b)[0]; m='pelvis' if b=='tail' else b; out[i]=rig(pp[i],m)
    if b!='tail': W[b]=(i,np.ones(len(i)))
ax=unit(TJ[7]-TJ[0]); ln=np.linalg.norm(TJ[1]-TJ[0])
def tw(p): s=np.clip((p+up-TJ[0])@ax/ln-.5,-1,7); j=np.floor(s).astype(int); f=s-j; w=np.zeros((len(p),9)); w[np.arange(len(p)),j+1]=1-f; w[np.arange(len(p)),np.minimum(j+2,8)]+=f; return groups(w,['pelvis']+TAILB)
ti_=np.where(bn=='tail')[0]
# a spike moves as one piece with the spot it stands on
mid=np.zeros_like(pp); ids=R['parts_id']; cn_=np.bincount(ids); 
for a in range(3): mid[:,a]=(np.bincount(ids,out[:,a])/np.maximum(cn_,1))[ids]
for b,(i,x) in tw(mid[ti_]).items(): W[b]=(np.r_[W[b][0],ti_[i]],np.r_[W[b][1],x]) if b in W else (ti_[i],x)
rot_={b:Mh['pelvis' if b=='tail' else b][0] for b in np.unique(bn)}
def turn(d): o=np.zeros_like(d); [o.__setitem__(bn==b,d[bn==b]@rot_[b].T) for b in rot_]; return o
isH=(bn=='head')[:,None]; keys={'Size_'+k[6:]:turn(R[k].astype(float)) for k in R.files if k.startswith('slide_')}; keys.update({'Look_'+s:turn(np.where(isH,fc.move(s,pp),0)) for s in look})
cx=np.array([cell[k] for k in kinds])[kd]; puv=np.c_[(cx[:,0]+.01+.98*mu)/4,(cx[:,1]+.004+.992*np.clip(al,0,1))/2]; obj('Horns',out,pt,puv[pt.ravel()],M_['parts'],W,keys)
t=rig(R['tail'].astype(float),'pelvis'); obj('Tail',t,R['tail_f'],R['tail_uv'][R['tail_f'].ravel()],M_['tail'],tw(t))
kt=cKDTree(q)
# the wrap: hangs from the waist round everything, a closed plain ring at each height; it only widens downwards, in soft folds
arm_=lin_(ARMS(Bd)[:,None])[:,0]; WC=lambda *k,**j:wrapcloth(XS[arm_<.3],Bd.M['thigh_l'][2][2],*k,**j)
W0=WC(.045 if sex=='m' else .055,.23 if sex=='m' else .19); cl=[W0]
if sex=='f': cz=q0[Bd.grp('breast')>.5]; cz=cz[cz[:,1]<cz[:,1].min()+.03,2].mean(); cl.append(WC(.075,.085,nz=50,chest=cz))
for i,(a,f,c,r) in enumerate(cl): _,j=kt.query(a,k=4); obj(f'Underwear_{i+1}',a,f,None,plain(f'Cloth_{i}',.85),groups(Bd.W[j].mean(1),MAIN),{},c)
bpy.ops.export_scene.gltf(filepath=f'{OUT}/Draconid_{"Woman" if sex=="f" else "Man"}.glb',export_image_format='JPEG',export_jpeg_quality=90,export_morph_normal=False,export_vertex_color='MATERIAL',export_all_vertex_colors=False) ; print('points',sum(len(o.data.vertices) for o in bpy.data.objects if o.type=='MESH'),os.path.getsize(f'{OUT}/Draconid_{"Woman" if sex=="f" else "Man"}.glb')//1e5/10,'MB')
