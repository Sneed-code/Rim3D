import bpy,sys,os,math,numpy as np; from mathutils import Vector
kin,sex,out,lod,views=sys.argv[sys.argv.index('--')+1:][:5]
bpy.ops.wm.open_mainfile(filepath='/home/user/kin/gp/f.blend'); s=bpy.context.scene; s.unit_settings.scale_length=1; Z=np.load(f'out/kin_{kin}_{sex}.npz'); D=np.load(sex+'.npz'); K=dict(np.load('gp/k.npz'))
for o in list(bpy.data.objects):
    if o.type=='MESH' and o.name!=f'KinParts_{kin}_{sex}'+('' if lod=='0' else '_LOD'+lod): bpy.data.objects.remove(o)
parts=next(o for o in bpy.data.objects if o.type=='MESH'); 
for m in list(parts.modifiers): parts.modifiers.remove(m)
parts.parent=None; parts.shape_key_clear(); parts.scale=(.01,)*3
P=D['body_co'].astype(float); 
for n in('KinHead','KinBody','KinHands','KinFeet'): P[Z[n+'_i']]+=Z[n+'_d']
ls=D['body_ls']; lv=D['body_lv']; st=np.r_[0,np.cumsum(ls)]; F=[tuple(map(int,lv[a:b])) for a,b in zip(st[:-1],st[1:])]
def mesh(n,v,f,uv=None):
    me=bpy.data.meshes.new(n); me.from_pydata(v.tolist(),[],f); me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool)); o=bpy.data.objects.new(n,me); s.collection.objects.link(o)
    if uv is not None: me.uv_layers.new(name='uv').data.foreach_set('uv',uv.astype('f4').ravel())
    m=bpy.data.materials.new(n); m.use_nodes=True; me.materials.append(m); return o,m.node_tree
W=D['body_w']; g=list(D['body_g'])
import json; tx='/mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/'
G=np.load(f'g_{sex}_Tank.npz'); gv=G['m0_co'].astype(float); gs=np.r_[0,np.cumsum(G['m0_ls'])]; gf=[tuple(map(int,G['m0_lv'][a:b])) for a,b in zip(gs[:-1],gs[1:])]
from mathutils.kdtree import KDTree
kd=KDTree(len(gv)); [kd.insert(p,i) for i,p in enumerate(gv)]; kd.balance(); under=np.array([kd.find(p)[2]<.02 for p in P])
under&=False
L_=np.load('g_%s_%s.npz'%(sex,'JeansClassic' if sex.endswith('Female') else 'PantsCargo')); lv_=L_['m0_co'].astype(float); ls_=np.r_[0,np.cumsum(L_['m0_ls'])]; lf_=[tuple(map(int,L_['m0_lv'][a:b])) for a,b in zip(ls_[:-1],ls_[1:])]   # always dressed
under|=(P[:,2]<lv_[:,2].max()-.01)&(P[:,2]>lv_[:,2].min()+.05)&(np.abs(P[:,0])<.30); ln_=bpy.data.meshes.new('p'); ln_.from_pydata(lv_.tolist(),[],lf_); lv_=lv_+np.array([v.normal[:] for v in ln_.vertices])*.003
gn=bpy.data.meshes.new('q'); gn.from_pydata(gv.tolist(),[],gf); gv=gv+np.array([v.normal[:] for v in gn.vertices])*.005
no=lambda nt,t,**k:[(lambda n:([setattr(n,a,b) for a,b in k.items()],n)[1])(nt.nodes.new(t))][0]
def tex(nt,p,nc=True,uv=None):
    i=no(nt,'ShaderNodeTexImage'); i.image=bpy.data.images.load(os.path.abspath(p)); 
    if nc: i.image.colorspace_settings.name='Non-Color'
    if uv: q=no(nt,'ShaderNodeUVMap',uv_map=uv); nt.links.new(q.outputs[0],i.inputs[0])
    return i
o,nt=mesh('body',P,[f for f in F if not all(under[i] for i in f)],None); me=o.data; keep=[k for k,f in enumerate(F) if not all(under[i] for i in f)]; u=np.concatenate([np.arange(st[k],st[k+1]) for k in keep]); me.uv_layers.new(name='uv').data.foreach_set('uv',D['body_uv'][u].astype('f4').ravel())
b=nt.nodes['Principled BSDF']; c=tex(nt,'gp/col.png',False); nt.links.new(c.outputs[0],b.inputs['Base Color']); h=tex(nt,'gp/hei.png'); bu=no(nt,'ShaderNodeBump'); bu.inputs['Strength'].default_value=.5; bu.inputs['Distance'].default_value=.0009; nt.links.new(h.outputs[0],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal']); b.inputs['Roughness'].default_value=.62; b.inputs['Sheen Weight'].default_value=.25; b.inputs['Sheen Roughness'].default_value=.4
nt=mesh('trousers',lv_,lf_,L_['m0_uv'])[1]; b=nt.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.045,.05,.06,1); b.inputs['Roughness'].default_value=.9
nt=mesh('tank',gv,gf,G['m0_uv'])[1]; b=nt.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.03,.035,.03,1); b.inputs['Roughness'].default_value=.9
E_=Z['eyes']+Z['eyes_d']; es=np.r_[0,np.cumsum(D['eyes_ls'])]; o,nt=mesh('eyes',E_,[tuple(map(int,D['eyes_lv'][a:b_])) for a,b_ in zip(es[:-1],es[1:])],D['eyes_uv']); b=nt.nodes['Principled BSDF']; t=tex(nt,'/mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/CreatorFemale/CreatorFemale.fbm/brown_eye.png',False); hs=no(nt,'ShaderNodeMix',data_type='RGBA',blend_type='MULTIPLY'); hs.inputs[0].default_value=1; hs.inputs[7].default_value=(5,3.6,.6,1); nt.links.new(t.outputs[0],hs.inputs[6]); nt.links.new(hs.outputs[2],b.inputs['Base Color']); b.inputs['Roughness'].default_value=.1
# parts
def math_(nt,op,a,b_):
    n=no(nt,'ShaderNodeMath',operation=op)
    for i,x in enumerate((a,b_)):
        if hasattr(x,'links'): nt.links.new(x,n.inputs[i])
        else: n.inputs[i].default_value=x
    return n.outputs[0]
def mix(nt,f,a,b_):
    n=no(nt,'ShaderNodeMix',data_type='RGBA'); 
    for i,x in((0,f),(6,a),(7,b_)):
        if hasattr(x,'links'): nt.links.new(x,n.inputs[i])
        else: n.inputs[i].default_value=x if i==0 else (*x,1)
    return n.outputs[2]
k3=lambda n:tuple(float(x) for x in K.get(n,K['spot'])); wolf=kin=='wolf'
def coat(nt,tone):
    a=no(nt,'ShaderNodeVertexColor',layer_name='Coat'); s_=no(nt,'ShaderNodeSeparateColor'); nt.links.new(a.outputs[0],s_.inputs[0]); r,g_,bl=s_.outputs; q=mix(nt,bl,k3('base'),k3('pale')); q=mix(nt,g_,q,k3('warm' if wolf else 'fill')); 
    sp=math_(nt,'GREATER_THAN',r,tone if wolf else .5); q=mix(nt,sp,q,k3('spot')); return mix(nt,a.outputs[1],q,k3('mark'))
wu=lambda nt:(lambda q,s_:(nt.links.new(q.outputs[0],s_.inputs[0]),s_)[1])(no(nt,'ShaderNodeUVMap',uv_map='What'),no(nt,'ShaderNodeSeparateXYZ'))
for m in parts.data.materials:
    m.use_nodes=True; nt=m.node_tree; b=nt.nodes['Principled BSDF']; w=wu(nt); kind=math_(nt,'MODULO',math_(nt,'ADD',w.outputs[0],.5),10.)
    if 'Fur' in m.name:
        t=tex(nt,'gp/KinStrands.png',uv='Strands'); se=no(nt,'ShaderNodeSeparateColor'); nt.links.new(t.outputs[0],se.inputs[0]); q=coat(nt,se.outputs[1]); wi=math_(nt,'GREATER_THAN',kind,6.0); q=mix(nt,wi,q,k3('pale')); 
        sh=math_(nt,'MULTIPLY',math_(nt,'ADD',math_(nt,'MULTIPLY',w.outputs[1],.45),.62),math_(nt,'ADD',math_(nt,'MULTIPLY',se.outputs[1],.35),.8)); v=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(q,v.inputs[0]); nt.links.new(sh,v.inputs[3]); nt.links.new(v.outputs[0],b.inputs['Base Color']); nt.links.new(math_(nt,'GREATER_THAN',se.outputs[0],.35),b.inputs['Alpha']); b.inputs['Roughness'].default_value=.6; b.inputs['Sheen Weight'].default_value=.2
    else:
        q=coat(nt,.5); lt=lambda x:math_(nt,'GREATER_THAN',kind,x); sk=[x*1.6 for x in k3('skin')]
        ear=math_(nt,'MULTIPLY',math_(nt,'MULTIPLY',lt(1),math_(nt,'LESS_THAN',kind,2.)),w.outputs[1]); q=mix(nt,ear,q,sk); q=mix(nt,lt(2),q,(.05,.04,.03)); a=no(nt,'ShaderNodeVertexColor',layer_name='Coat'); q=mix(nt,lt(3),q,(0,0,0)); 
        z=no(nt,'ShaderNodeMix',data_type='RGBA'); nt.links.new(lt(3),z.inputs[0]); nt.links.new(q,z.inputs[6]); nt.links.new(a.outputs[0],z.inputs[7]); q=mix(nt,lt(4),z.outputs[2],(.6,.6,.6)); nt.links.new(q,b.inputs['Base Color']); nt.links.new(mix(nt,lt(2),(.6,.6,.6),(.25,.25,.25)),b.inputs['Roughness'])
w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; nt=w.node_tree; e=nt.nodes.new('ShaderNodeTexEnvironment'); e.image=bpy.data.images.load(os.path.abspath('hdr/mossy_forest.hdr')); nt.links.new(e.outputs[0],nt.nodes['Background'].inputs[0])
def area(p,t,size,en,col):
    l=bpy.data.lights.new('a','AREA'); l.energy=en; l.size=size; l.color=col; o=bpy.data.objects.new('a',l); o.location=p; o.rotation_euler=(Vector(p)-Vector(t)).to_track_quat('Z','Y').to_euler(); s.collection.objects.link(o)
A=Vector(Z['c'])+Vector((0,.03,-.06)); area((A[0]-1.1,A[1]-1.5,A[2]+1),A,.8,40,(1,.95,.88)); area((A[0]+1.4,A[1]+.7,A[2]+.8),A,.9,30,(.85,.92,1))
s.render.engine='CYCLES'; s.cycles.samples=32; s.cycles.use_denoising=True; s.cycles.transparent_max_bounces=24; s.view_settings.view_transform='AgX'; s.view_settings.exposure=.1; s.render.resolution_x,s.render.resolution_y=800,900
cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera=cam; cam.data.lens=85; cam.data.clip_start=.02
V=dict(face=(-32,1,.85,A),bust=(20,2,1.5,A),far=(20,2,10.,A-Vector((0,0,.6))),back=(150,5,2.6,A-Vector((0,0,.5))),full=(25,3,4.6,Vector((0,0,.85))))
for n in views.split(','):
    y,p,d,at=V[n]; y,p=math.radians(y),math.radians(p); q=Vector((math.sin(y)*math.cos(p),-math.cos(y)*math.cos(p),math.sin(p))); cam.location=Vector(at)+q*d; cam.rotation_euler=q.to_track_quat('Z','Y').to_euler(); s.render.filepath=out+'_'+n+'.png'; bpy.ops.render.render(write_still=True)
