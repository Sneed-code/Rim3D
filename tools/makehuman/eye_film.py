"""Close-up film of a person's eyes, from the rules' own numbers (csv of colony::BodyLife's pose per frame).
blender -b --python film.py -- who csv out first last step width samples"""
import bpy,sys,os,math,numpy as np; from mathutils import Vector
who,CSV,OUT,A0,A1,ST,WI,SP=sys.argv[sys.argv.index('--')+1:][:8]
sys.path.insert(0,'/home/user/eye'); import eye_bake as EB
rows=[l.strip().split(',') for l in open(CSV)]; ROW=np.array([[float(x) for x in r[2:]] for r in rows])   # headYaw headPitch eyeYaw eyePitch verge shut wide fear lean duck breath
KIN=who=='fox'
no=lambda nt,t,**k:[(lambda n:([setattr(n,a,b) for a,b in k.items()],n)[1])(nt.nodes.new(t))][0]
if KIN:
    src=open('/home/user/rim3d/tools/kin/tongue_film.py').read(); src=src[:src.index('for f_ in range(int(A0)')].replace("'Face_AK_jawOpen',","'Face_AK_jawOpen','Face_AK_eyeBlinkLeft','Face_AK_eyeBlinkRight','Face_AK_eyeWideLeft','Face_AK_eyeWideRight',")
    np.savetxt('/tmp/film/zero.csv',np.zeros((2,10)),delimiter=','); keep=sys.argv; sys.argv=['x','--','fox','CreatorFemale','gp_fox','/home/user/kin/gp_fox/f.blend','/tmp/film/zero.csv','front','0','1','1',WI,SP]; os.chdir('/home/user/kin'); W0=OUT,ROW,A0,A1,ST; exec(src,globals()); OUT,ROW,A0,A1,ST=W0; sys.argv=keep
    DD,base,eyeco=D,P,E_; bpy.data.objects.remove(O['eyes'])
else:
    sex=dict(man='CreatorMale',woman='CreatorFemale')[who]; TX=f'/mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/{sex}/'
    bpy.ops.wm.open_mainfile(filepath=f'/home/user/eye/{sex}.blend'); hn=dict(man='short04',woman='ponytail01')[who]; ho=next(o for o in bpy.data.objects if hn in o.name); M=np.array(ho.matrix_world); hc=np.array([p.co[:] for p in ho.data.shape_keys.key_blocks[0].data]) @M[:3,:3].T+M[:3,3]; hf=[tuple(p.vertices) for p in ho.data.polygons]; hu=np.array([l.uv[:] for l in ho.data.uv_layers[0].data])
    bpy.ops.wm.read_factory_settings(use_empty=True); s=bpy.context.scene; DD=np.load(f'/home/user/eye/{sex}.npz'); D=DD; base=DD['body_co'].astype(float); eyeco=DD['eyes_co'].astype(float)
    def mesh(n,v,f,uv=None):
        me=bpy.data.meshes.new(n); me.from_pydata(v.tolist(),[],f); me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool)); o=bpy.data.objects.new(n,me); s.collection.objects.link(o)
        if uv is not None: me.uv_layers.new(name='uv').data.foreach_set('uv',uv.astype('f4').ravel())
        m=bpy.data.materials.new(n); m.use_nodes=True; me.materials.append(m); return o,m.node_tree
    def tex(nt,p,nc=True):
        i=no(nt,'ShaderNodeTexImage'); i.image=bpy.data.images.load(p,check_existing=True)
        if nc: i.image.colorspace_settings.name='Non-Color'
        return i
    def math_(nt,op,a,b_):
        n=no(nt,'ShaderNodeMath',operation=op)
        for i,x in enumerate((a,b_)):
            if hasattr(x,'links'): nt.links.new(x,n.inputs[i])
            else: n.inputs[i].default_value=x
        return n.outputs[0]
    def faces(k): st=np.r_[0,np.cumsum(DD[k+'_ls'])]; return [tuple(map(int,DD[k+'_lv'][a:b])) for a,b in zip(st[:-1],st[1:])]
    G=np.load(f'/home/user/kin/g_{sex}_Tank.npz'); gv=G['m0_co'].astype(float); gs=np.r_[0,np.cumsum(G['m0_ls'])]; gf=[tuple(map(int,G['m0_lv'][a:b])) for a,b in zip(gs[:-1],gs[1:])]
    from mathutils.kdtree import KDTree
    kd=KDTree(len(gv)); [kd.insert(p,i) for i,p in enumerate(gv)]; kd.balance(); gm=bpy.data.meshes.new('n'); gm.from_pydata(gv.tolist(),[],gf); gN=np.array([v.normal[:] for v in gm.vertices]); gv=gv+gN*.004
    from collections import Counter
    c_=Counter(tuple(sorted((f[i],f[(i+1)%len(f)]))) for f in gf for i in range(len(f))); ed=np.zeros(len(gv),bool); ed[[i for e,k in c_.items() if k==1 for i in e]]=True
    q=[kd.find(p) for p in base]; under=np.array([x[2]<.02 and not ed[x[1]] for x in q])|(base[:,2]<gv[:,2].min()+.02)
    # the head and the shoulders; nothing of the body under the clothes is built
    F=faces('body'); st=np.r_[0,np.cumsum(DD['body_ls'])]; keep_=[k for k,f in enumerate(F) if not all(under[i] for i in f)]; u=np.concatenate([np.arange(st[k],st[k+1]) for k in keep_]); O={}; O['body'],nt=mesh('body',base,[F[k] for k in keep_],DD['body_uv'][u])
    b=nt.nodes['Principled BSDF']; c=tex(nt,TX+'skin_scan.png',False); hs=no(nt,'ShaderNodeHueSaturation'); hs.inputs['Value'].default_value=dict(man=.92,woman=1.)[who]; nt.links.new(c.outputs[0],hs.inputs['Color']); nt.links.new(hs.outputs[0],b.inputs['Base Color']); r=tex(nt,TX+'skin_scan_rough.png'); nt.links.new(math_(nt,'MULTIPLY',r.outputs[0],1.),b.inputs['Roughness'])
    n=tex(nt,TX+'skin_scan_normal.png'); sp=no(nt,'ShaderNodeSeparateColor'); nt.links.new(n.outputs[0],sp.inputs[0]); cb=no(nt,'ShaderNodeCombineColor'); nt.links.new(sp.outputs[0],cb.inputs[0]); nt.links.new(math_(nt,'SUBTRACT',1.,sp.outputs[1]),cb.inputs[1]); nt.links.new(sp.outputs[2],cb.inputs[2]); nm=no(nt,'ShaderNodeNormalMap'); nm.inputs[0].default_value=1.; nt.links.new(cb.outputs[0],nm.inputs[1]); nt.links.new(nm.outputs[0],b.inputs['Normal'])
    b.inputs['Subsurface Weight'].default_value=.22; b.inputs['Subsurface Radius'].default_value=(1.,.35,.2); b.inputs['Subsurface Scale'].default_value=.006; b.inputs['Specular IOR Level'].default_value=.4
    TE=lambda p:TX+f'{sex}.fbm/'+p
    for k,p,col in(('teeth','teeth.png',None),('lash','eyelashes01.png',(.008,.006,.005)),('brow',dict(man='eyebrow002.png',woman='eyebrow001.png')[who],dict(man=(.035,.02,.012),woman=(.06,.032,.018))[who])):
        p=TE(p); p=p if os.path.exists(p) else p.replace('CreatorMale','CreatorFemale'); O[k],nt=mesh(k,DD[k+'_co'].astype(float),faces(k),DD[k+'_uv']); b=nt.nodes['Principled BSDF']; t=tex(nt,p,False); b.inputs['Roughness'].default_value=.5
        if col: b.inputs['Base Color'].default_value=(*col,1); nt.links.new(t.outputs[1],b.inputs['Alpha'])
        else: nt.links.new(t.outputs[0],b.inputs['Base Color'])
    O['hair'],nt=mesh('hair',hc,hf,hu); b=nt.nodes['Principled BSDF']; t=tex(nt,TE(hn+'_diffuse.png'),False); g_=no(nt,'ShaderNodeRGBToBW'); nt.links.new(t.outputs[0],g_.inputs[0]); rp=no(nt,'ShaderNodeMapRange'); rp.inputs[2].default_value=.6; rp.inputs[3].default_value=.0; rp.inputs[4].default_value=2.2; nt.links.new(g_.outputs[0],rp.inputs[0]); v=no(nt,'ShaderNodeVectorMath',operation='SCALE'); v.inputs[0].default_value=dict(man=(.055,.030,.017),woman=(.13,.055,.022))[who]; nt.links.new(rp.outputs[0],v.inputs[3]); nt.links.new(v.outputs[0],b.inputs['Base Color']); nt.links.new(t.outputs[1],b.inputs['Alpha']); b.inputs['Roughness'].default_value=.8; b.inputs['Specular IOR Level'].default_value=.12
    O['tank'],nt=mesh('tank',gv,gf,G['m0_uv']); b=nt.nodes['Principled BSDF']; b.inputs['Roughness'].default_value=.9; tc=no(nt,'ShaderNodeTexCoord'); w1=[no(nt,'ShaderNodeTexWave',bands_direction=x) for x in 'XZ']; nz=no(nt,'ShaderNodeTexNoise'); nz.inputs['Scale'].default_value=9; nz.inputs['Detail'].default_value=8
    for x in w1: x.inputs['Scale'].default_value=170; x.inputs['Distortion'].default_value=.6; nt.links.new(tc.outputs['Generated'],x.inputs[0])
    h=math_(nt,'MULTIPLY',w1[0].outputs[1],w1[1].outputs[1]); v=no(nt,'ShaderNodeVectorMath',operation='SCALE'); v.inputs[0].default_value=dict(man=(.06,.075,.05),woman=(.10,.055,.045))[who]; nt.links.new(math_(nt,'ADD',.35,math_(nt,'ADD',math_(nt,'MULTIPLY',h,.5),nz.outputs[0])),v.inputs[3]); nt.links.new(v.outputs[0],b.inputs['Base Color']); bu=no(nt,'ShaderNodeBump'); bu.inputs['Distance'].default_value=.0006; nt.links.new(h,bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
    w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; nt=w.node_tree; e=nt.nodes.new('ShaderNodeTexEnvironment'); e.image=bpy.data.images.load('/home/user/kin/hdr/mossy_forest.hdr'); nt.links.new(e.outputs[0],nt.nodes['Background'].inputs[0])
    def area(p,t,size,en,col):
        l=bpy.data.lights.new('a','AREA'); l.energy=en; l.size=size; l.color=col; o=bpy.data.objects.new('a',l); o.location=p; o.rotation_euler=(Vector(p)-Vector(t)).to_track_quat('Z','Y').to_euler(); s.collection.objects.link(o)
    A=Vector((eyeco.min(0)+eyeco.max(0))/2); area((A[0]-1.1,A[1]-1.5,A[2]+1),A,.35,34,(1,.95,.88)); area((A[0]+1.4,A[1]+.7,A[2]+.8),A,.9,30,(.85,.92,1))
    s.render.engine='CYCLES'; s.cycles.use_denoising=True; s.cycles.transparent_max_bounces=16; s.view_settings.view_transform='AgX'; s.view_settings.exposure=.35; cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera=cam; cam.data.lens=85; cam.data.clip_start=.02
    norm=lambda W_:W_/np.maximum(W_.sum(1,keepdims=True),1e-6); bw=norm(DD['body_w'].astype(float)); bg=list(DD['body_g'])
s.cycles.samples=int(SP); w_=int(WI); s.render.resolution_x,s.render.resolution_y=w_,w_*5//8//2*2; s.cycles.max_bounces=2; s.cycles.diffuse_bounces=1; s.cycles.glossy_bounces=1; s.cycles.denoising_quality='BALANCED'; s.cycles.adaptive_threshold=.03; s.render.use_persistent_data=True; s.cycles.denoising_prefilter='FAST'
s.render.image_settings.file_format='JPEG'; s.render.image_settings.quality=94
ec=(eyeco.min(0)+eyeco.max(0))/2; EC=Vector(ec); d=dict(man=.50,woman=.46,fox=.70)[who]; yw=math.radians(dict(man=4,woman=10,fox=26)[who]); q=Vector((math.sin(yw),-math.cos(yw),.02)); at=EC+Vector((dict(man=0,woman=0,fox=.02)[who],.03,dict(man=-.004,woman=.004,fox=-.010)[who])); cam.location=at+q*d; cam.rotation_euler=q.to_track_quat('Z','Y').to_euler(); cam.data.dof.use_dof=True; cam.data.dof.focus_distance=d-.04; cam.data.dof.aperture_fstop=5.6
def glint(at,en,size):
    l=bpy.data.lights.new('g','AREA'); l.shape='DISK'; l.energy=en; l.size=size; o=bpy.data.objects.new('g',l); o.location=at; o.rotation_euler=(Vector(at)-EC).to_track_quat('Z','Y').to_euler(); s.collection.objects.link(o)
glint(EC+q*.75+Vector((-.30,0,.34)),1.3 if not KIN else .9,.10)
# the eyes
EYE=dict(man=lambda:EB.Eye(False,(.20,.26,.30),(.09,.15,.20),(.34,.34),(.60,.60),3),woman=lambda:EB.Eye(False,(.26,.13,.045),(.12,.065,.026),(.34,.34),(.60,.60),5),fox=lambda:EB.Eye(True,(.58,.30,.045),(.44,.155,.018),(.66,.16),(.72,.56),4))[who]()
SH=EB.shell(eyeco,DD['eyes_lv'],DD['eyes_ls'],DD['eyes_uv']); IM={}
for sg in(1,-1):
    p,f,uv=SH[sg]; o,nt=mesh('eye%d'%sg,p,f,uv); O['eye%d'%sg]=o; b=nt.nodes['Principled BSDF']; ims=[]
    for k in('c','h'): im=bpy.data.images.new(f'{k}{sg}',EB.N,EB.N,float_buffer=True); im.colorspace_settings.name='Non-Color'; ims.append(im); t=no(nt,'ShaderNodeTexImage'); t.image=im; t.extension='EXTEND'; ims.append(t)
    IM[sg]=ims[0],ims[2]; nt.links.new(ims[1].outputs[0],b.inputs['Base Color']); bu=no(nt,'ShaderNodeBump'); bu.inputs['Distance'].default_value=.01; bu.inputs['Strength'].default_value=1; nt.links.new(ims[3].outputs[0],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Coat Normal']); b.inputs['Roughness'].default_value=.55; b.inputs['Specular IOR Level'].default_value=.1; b.inputs['Coat Weight'].default_value=.7 if not KIN else .5; b.inputs['Coat Roughness'].default_value=.04
    if not KIN: b.inputs['Subsurface Weight'].default_value=.1; b.inputs['Subsurface Scale'].default_value=.002
def eyes_(L):
    for sg in(1,-1):
        c,h=EYE.bake(sg,L[2],L[3],L[4],L[7])
        for im,a in zip(IM[sg],(c,np.repeat(h[...,None],3,-1))): im.pixels.foreach_set(np.concatenate([a,np.ones(a.shape[:2]+(1,),'f4')],-1).ravel()); im.update()
def R_(ax,deg): a=math.radians(deg); c,s_=math.cos(a),math.sin(a); return np.array([[c,-s_,0],[s_,c,0],[0,0,1]]) if ax=='z' else np.array([[1,0,0],[0,c,-s_],[0,s_,c]])
PARTS=() if KIN else ('body','teeth','lash','brow')
KD={}
if not KIN:
    for k in PARTS:
        n=list(DD[k+'_keys'])
        for u in('eyeBlinkLeft','eyeBlinkRight','eyeWideLeft','eyeWideRight','jawOpen'):
            if 'Face_AK_'+u in n: KD[k,u]=DD[k+'_d'][n.index('Face_AK_'+u)].astype(float)
    bn=list(DD['bones']); H_=lambda n:DD['bh'][bn.index(n)].astype(float); par_={}
    HW=dict(neck=sum((bw[:,i] for i,n in enumerate(bg) if n.startswith('neck')),np.zeros(len(bw))),head=sum((bw[:,i] for i,n in enumerate(bg) if n in('head','jaw') or 'eye' in n.lower() or n.startswith('tongue')),np.zeros(len(bw)))); print('head weights',HW['head'].max(),[n for n in bg if 'neck' in n or 'head' in n])
def put_(o_,c): o_.data.vertices.foreach_set('co',c.astype('f4').ravel()); o_.data.update()
def pose_human(L):
    hy,hp=L[0],L[1]; Hn,Hh=H_('neck_01'),H_('head'); th=np.degrees(0)
    chest=R_('z',-hy*.15); neck=R_('z',-hy*.5)@R_('x',hp*.4); head=R_('z',-hy)@R_('x',hp)
    lean=L[8]*.5; bw_=R_('x',lean); Hc=H_('spine_04') if 'spine_04' in bn else Hn-np.array([0,0,.15])
    def go(c,wn,wh):
        a=c@np.eye(3); n=(c-Hn)@neck.T+Hn; Hh2=(Hh-Hn)@neck.T+Hn; h=(c-Hh)@head.T+Hh2; wt=np.clip(1-wn-wh,0,1)[:,None]; o=a*wt+n*wn[:,None]+h*wh[:,None]; return (o-Hc)@bw_.T+Hc
    for k in PARTS:
        c=DD[k+'_co'].astype(float);
        for u,x in(('eyeBlinkLeft',L[5]),('eyeBlinkRight',L[5]),('eyeWideLeft',L[6]),('eyeWideRight',L[6]),('jawOpen',L[7]*.10)):
            if (k,u) in KD and x>0: c=c+x*KD[k,u]
        n_=len(c); put_(O[k],go(c,HW['neck'],HW['head']) if k=='body' else go(c,np.zeros(n_),np.ones(n_)))
    for k,c in(('hair',hc),('eye1',SH[1][0]),('eye-1',SH[-1][0])): put_(O[k],go(c,np.zeros(len(c)),np.ones(len(c))))
    put_(O['tank'],go(gv,np.zeros(len(gv)),np.zeros(len(gv))))
def pose_kin(L):
    p=pose([0,0,0,0,0,L[0],L[1],0,0,L[8]*.5]); bl,wd=L[5],L[6]; q=P.copy(); K_=KE['Basis'].copy()
    for u,x in(('eyeBlinkLeft',bl),('eyeBlinkRight',bl),('eyeWideLeft',wd),('eyeWideRight',wd),('jawOpen',L[7]*.12)):
        if x<=0: continue
        d_=D['body_d'][Dk.index('Face_AK_'+u)].astype(float)
        if f'Face_{u}_i' in Z: d_[Z[f'Face_{u}_i']]+=Z[f'Face_{u}_d']
        q+=x*d_
        if 'Face_AK_'+u in KE: K_+=x*(KE['Face_AK_'+u]-KE['Basis'])
    put(O['body'],lbs(q,bw,bg,p)); put(parts,lbs(K_,PW,VG,p))
    for sg in(1,-1): put(O['eye%d'%sg],SH[sg][0]@p.R['head'].T+p.T['head'])
    for o_,c,w0 in CL: put(o_,lbs(c,w0,bg,p))
for m_ in bpy.data.materials:
    for n_ in (m_.node_tree.nodes if m_.node_tree else ()):
        if n_.type=='BSDF_PRINCIPLED': n_.subsurface_method='BURLEY'
import time
for f_ in range(int(A0),min(int(A1),len(ROW)),int(ST)):
    fn=f'{OUT}_{f_:03d}.jpg'
    if os.path.exists(fn): continue
    t=time.time(); L=ROW[f_]; eyes_(L); (pose_kin if KIN else pose_human)(L); t1=time.time(); s.render.filepath=fn; bpy.ops.render.render(write_still=True); print('FRAME',f_,round(t1-t,2),round(time.time()-t1,2),flush=True)
