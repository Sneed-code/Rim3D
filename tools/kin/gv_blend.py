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
# The body as the game draws it near the camera (mh_smooth.py on the human shape, every move carried along): never finer than the game's.
sys.path.insert(0,'/home/user/rim3d/tools/makehuman')
def face_moves():
    "whole faces (FACES: name -> ARKit unit weights as the game sets them), the human's own move and the kin's on top"
    K=list(D['body_keys']); out=[]
    for u in globals().get('FACES',{}).values():
        d=np.zeros_like(D['body_co'],float)
        for n,w in u.items():
            if 'Face_AK_'+n in K: d+=w*D['body_d'][K.index('Face_AK_'+n)]
            if f'Face_{n}_i' in Z: d[Z[f'Face_{n}_i']]+=w*Z[f'Face_{n}_d']
        out.append(d)
    return out
def game_body():
    global P,F,st,UVB,W,JO,XO
    from mh_smooth import smooth_body
    a=D['body_co'].astype(float); jaw=D['body_d'][list(D['body_keys']).index('Face_AK_jawOpen')].astype(float); jaw[Z['Face_jawOpen_i']]+=Z['Face_jawOpen_d']
    me=bpy.data.meshes.new('gb'); me.from_pydata(a.tolist(),[],F); me.uv_layers.new(name='uv').data.foreach_set('uv',D['body_uv'].astype('f4').ravel()); o=bpy.data.objects.new('gb',me); s.collection.objects.link(o)
    for n in g: o.vertex_groups.new(name=n)
    for i,k in zip(*np.nonzero(W>1e-4)): o.vertex_groups[int(k)].add([int(i)],float(W[i,k]),'REPLACE')
    for n,q in[('Basis',a),('Kin',P),('Jaw',a+jaw)]+[('X%d'%i,a+d) for i,d in enumerate(face_moves())]: o.shape_key_add(name=n).data.foreach_set('co',q.astype('f4').ravel())
    bpy.context.view_layer.update(); smooth_body(o); m=o.data; n=len(m.vertices)
    rd=lambda d: (lambda x:(d.foreach_get('co',x),x.reshape(-1,3).astype(float))[1])(np.empty(n*3,'f4')); q=[rd(k.data) for k in m.shape_keys.key_blocks]; P=q[1]; JO=q[2]-q[0]; XO=[x-q[0] for x in q[3:]]
    F=[tuple(f.vertices) for f in m.polygons]; st=np.r_[0,np.cumsum([len(f) for f in F])]; UVB=np.empty(st[-1]*2,'f4'); m.uv_layers[0].data.foreach_get('uv',UVB); UVB=UVB.reshape(-1,2); W=np.zeros((n,len(g)),'f4')
    for v in m.vertices:
        for x in v.groups: W[v.index,x.group]=x.weight
    bpy.data.objects.remove(o)
UVB=D['body_uv']; game_body()
import json; tx='/mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/'
G=np.load(f'g_{sex}_Tank.npz'); gv=G['m0_co'].astype(float); gs=np.r_[0,np.cumsum(G['m0_ls'])]; gf=[tuple(map(int,G['m0_lv'][a:b])) for a,b in zip(gs[:-1],gs[1:])]
from mathutils.kdtree import KDTree
sys.path.insert(0,'/home/user/rim3d/tools/makehuman'); from mh_kin import follow,settled   # clothes go along as in the game
P1=D['body_co'].astype(float); dP=np.zeros_like(P1)
for n in('KinHead','KinBody'): dP[Z[n+'_i']]+=Z[n+'_d']
gv=gv+(settled(gv,follow(gv,P1,[dP])[0],P1+dP) if kin in('lizard','snake') else follow(gv,P1,[dP])[0])
kd=KDTree(len(gv)); [kd.insert(p,i) for i,p in enumerate(gv)]; kd.balance(); under=np.array([kd.find(p)[2]<.02 for p in P])
q_=np.array([kd.find_n(p,1)[0] for p in P],dtype=object); nn_=np.array([x[1] for x in q_],int); dd_=np.array([x[2] for x in q_],float)
gm_=bpy.data.meshes.new('n'); gm_.from_pydata(gv.tolist(),[],gf); gN=np.array([v.normal[:] for v in gm_.vertices]); ed_=np.zeros(len(gv),bool)
from collections import Counter
c_=Counter(tuple(sorted((f[i],f[(i+1)%len(f)]))) for f in gf for i in range(len(f))); ed_[[i for e,k in c_.items() if k==1 for i in e]]=True
under=(dd_<.02)&~ed_[nn_]
for _ in range(2):      # skin a little way in under an edge stays: a strap may stand off it
    e_=np.array([(f[i],f[(i+1)%len(f)]) for f in F for i in range(len(f))]); q_=under.copy(); np.logical_and.at(q_,e_[:,0],under[e_[:,1]]); np.logical_and.at(q_,e_[:,1],under[e_[:,0]]); under=q_
L_=np.load('g_%s_%s.npz'%(sex,'JeansClassic')); lv_=L_['m0_co'].astype(float); lv_=lv_+follow(lv_,P1,[dP])[0]; ls_=np.r_[0,np.cumsum(L_['m0_ls'])]; lf_=[tuple(map(int,L_['m0_lv'][a:b])) for a,b in zip(ls_[:-1],ls_[1:])]   # always dressed
lk_=[lv_[list(f),2].min()<gv[:,2].min()+.03 for f in lf_]; luv_=L_['m0_uv'][np.repeat(lk_,[len(f) for f in lf_])]; lf_=[f for f,k in zip(lf_,lk_) if k]      # what lies under the shirt is not drawn, as in the game
under|=(P[:,2]<lv_[:,2].max()-.01)&(P[:,2]>lv_[:,2].min()+.05)&(np.abs(P[:,0])<.30); ln_=bpy.data.meshes.new('p'); ln_.from_pydata(lv_.tolist(),[],lf_); lv_=lv_+np.array([v.normal[:] for v in ln_.vertices])*.003
gn=bpy.data.meshes.new('q'); gn.from_pydata(gv.tolist(),[],gf); gv=gv+np.array([v.normal[:] for v in gn.vertices])*(.0005 if kin in('lizard','snake') else .005)      # over fur a little further
no=lambda nt,t,**k:[(lambda n:([setattr(n,a,b) for a,b in k.items()],n)[1])(nt.nodes.new(t))][0]
def tex(nt,p,nc=True,uv=None):
    i=no(nt,'ShaderNodeTexImage'); i.image=bpy.data.images.load(os.path.abspath(p)); 
    if nc: i.image.colorspace_settings.name='Non-Color'
    if uv: q=no(nt,'ShaderNodeUVMap',uv_map=uv); nt.links.new(q.outputs[0],i.inputs[0])
    return i
o,nt=mesh('body',P,[f for f in F if not all(under[i] for i in f)],None); me=o.data; keep=[k for k,f in enumerate(F) if not all(under[i] for i in f)]; u=np.concatenate([np.arange(st[k],st[k+1]) for k in keep]); me.uv_layers.new(name='uv').data.foreach_set('uv',UVB[u].astype('f4').ravel())
b=nt.nodes['Principled BSDF']; c=tex(nt,'gp/col.png',False); nt.links.new(c.outputs[0],b.inputs['Base Color']); h=tex(nt,'gp/hei.png'); bu=no(nt,'ShaderNodeBump'); LIZ=kin in('lizard','snake','skink'); bu.inputs['Strength'].default_value=1. if LIZ else .5; bu.inputs['Distance'].default_value=.002 if LIZ else .0009; nt.links.new(h.outputs[0],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal']); b.inputs['Roughness'].default_value=.44 if LIZ else .62; b.inputs['Sheen Weight'].default_value=0. if LIZ else .25; b.inputs['Sheen Roughness'].default_value=.4
if LIZ:      # a nostril or the mouth's edge is a dull dark hole, no mirror; the lids are wet
    def two_(a_,b_,c_):
        r=[]
        for p_,x,y in(('bare',a_,b_),('wet',0.,c_-b_)): q_=no(nt,'ShaderNodeMapRange'); nt.links.new(tex(nt,'gp/'+p_+'.png').outputs[0],q_.inputs[0]); q_.inputs[3].default_value=x; q_.inputs[4].default_value=y; q_.clamp=False; r.append(q_.outputs[0])
        q_=no(nt,'ShaderNodeMath',operation='ADD'); [nt.links.new(x,q_.inputs[i]) for i,x in enumerate(r)]; return q_.outputs[0]
    nt.links.new(two_(.50 if kin=='snake' else .36,.95,.18),b.inputs['Roughness']); nt.links.new(two_(.34 if kin=='snake' else .5,.03,.6),b.inputs['Specular IOR Level'])
nt=mesh('trousers',lv_,lf_,luv_)[1]; b=nt.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.045,.05,.06,1); b.inputs['Roughness'].default_value=.9
nt=mesh('tank',gv,gf,G['m0_uv'])[1]; b=nt.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.03,.035,.03,1); b.inputs['Roughness'].default_value=.9
# locks whose root lies under cloth go too
kb=KDTree(len(P)); [kb.insert(x,i) for i,x in enumerate(P)]; kb.balance(); pm=parts.data; uw=[l for l in pm.uv_layers if l.name not in('Strands',)][-1].data
import bmesh
bm=bmesh.new(); bm.from_mesh(pm); bm.verts.ensure_lookup_table(); par=list(range(len(bm.verts)))
def rt(i):
    while par[i]!=i: par[i]=par[par[i]]; i=par[i]
    return i
fur=[i for i,m in enumerate(pm.materials) if m and 'Fur' in m.name]
for f in bm.faces:
    if f.material_index in fur:
        r=rt(f.verts[0].index)
        for v in f.verts[1:]: par[rt(v.index)]=r
sc=.01; root={}
for f in bm.faces:
    if f.material_index in fur:
        for v in f.verts:
            r=rt(v.index); d=kb.find(v.co*sc); 
            if r not in root or d[2]<root[r][0]: root[r]=(d[2],d[1])
gone=[f for f in bm.faces if f.material_index in fur and under[root[rt(f.verts[0].index)][1]] and root[rt(f.verts[0].index)][0]<.03]; bmesh.ops.delete(bm,geom=gone,context='FACES'); bm.to_mesh(pm); bm.free(); print('locks under cloth',len(gone))
E_=Z['eyes']+Z['eyes_d']; es=np.r_[0,np.cumsum(D['eyes_ls'])]; o,nt=mesh('eyes',E_,[tuple(map(int,D['eyes_lv'][a:b_])) for a,b_ in zip(es[:-1],es[1:])],D['eyes_uv']); b=nt.nodes['Principled BSDF']; t=tex(nt,'/mnt/user-data/uploads/Rim3D/game/Saved/MakeHuman/CreatorFemale/CreatorFemale.fbm/brown_eye.png',False); nt.links.new(t.outputs[1],b.inputs['Alpha']); nt.links.new(tex(nt,'gp/eye.png',False).outputs[0],b.inputs['Base Color']); b.inputs['Specular IOR Level'].default_value=.1; b.inputs['Coat Weight'].default_value=.45 if not LIZ else .9; b.inputs['Coat Roughness'].default_value=.06 if not LIZ else .025; b.inputs['Roughness'].default_value=.5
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
k3=lambda n:tuple(float(x) for x in K.get(n,K['spot'])); wolf=kin!='panther'
def soft_(nt,x,a,b_):
    n=no(nt,'ShaderNodeMapRange',interpolation_type='SMOOTHSTEP'); nt.links.new(x,n.inputs[0]); n.inputs[1].default_value=a; n.inputs[2].default_value=b_; return n.outputs[0]
def coat(nt,tone):
    a=no(nt,'ShaderNodeVertexColor',layer_name='Coat'); s_=no(nt,'ShaderNodeSeparateColor'); nt.links.new(a.outputs[0],s_.inputs[0]); r,g_,bl=s_.outputs; q=mix(nt,bl,k3('base'),k3('pale')); q=mix(nt,g_,q,k3('warm' if wolf else 'fill')); 
    sp=math_(nt,'GREATER_THAN',r,tone) if wolf else soft_(nt,r,.3,.7); q=mix(nt,sp,q,k3('spot')); q=mix(nt,a.outputs[1],q,k3('mark')); lo=math_(nt,'MINIMUM',math_(nt,'MINIMUM',r,bl),math_(nt,'MINIMUM',g_,a.outputs[1])); return mix(nt,math_(nt,'GREATER_THAN',lo,.8),q,k3('tip'))
wu=lambda nt:(lambda q,s_:(nt.links.new(q.outputs[0],s_.inputs[0]),s_)[1])(no(nt,'ShaderNodeUVMap',uv_map='What'),no(nt,'ShaderNodeSeparateXYZ'))
for m in parts.data.materials:
    m.use_nodes=True; nt=m.node_tree; b=nt.nodes['Principled BSDF']; w=wu(nt); kind=math_(nt,'MODULO',math_(nt,'ADD',w.outputs[0],.5),10.)
    if 'Fur' in m.name:
        t=tex(nt,'gp/KinStrands.png',uv='Strands'); se=no(nt,'ShaderNodeSeparateColor'); nt.links.new(t.outputs[0],se.inputs[0]); q=coat(nt,se.outputs[1]); wi=math_(nt,'GREATER_THAN',kind,6.0); q=mix(nt,wi,q,k3('pale')); 
        sh=math_(nt,'MULTIPLY',math_(nt,'ADD',math_(nt,'MULTIPLY',w.outputs[1],.45),.62),math_(nt,'ADD',math_(nt,'MULTIPLY',se.outputs[1],.35),.8)); v=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(q,v.inputs[0]); nt.links.new(sh,v.inputs[3]); nt.links.new(v.outputs[0],b.inputs['Base Color']); nt.links.new(math_(nt,'GREATER_THAN',se.outputs[0],.35),b.inputs['Alpha']); b.inputs['Roughness'].default_value=.6; b.inputs['Sheen Weight'].default_value=.2
    else:
        q=coat(nt,.5); lt=lambda x:math_(nt,'GREATER_THAN',kind,x); sk=[x*1.5+y for x,y in zip(k3('skin'),(.03,.012,.01))]
        hh=tex(nt,'gp/KinScales.png' if LIZ else 'gp/KinHairs.png',uv='Strands'); hs=no(nt,'ShaderNodeSeparateColor'); nt.links.new(hh.outputs[0],hs.inputs[0]); hr,hg,hb=hs.outputs[:3]; q=coat(nt,hr)
        lin_=lambda x,m,a:math_(nt,'ADD',math_(nt,'MULTIPLY',x,m),a); sh=math_(nt,'MULTIPLY',lin_(hb,1.613,0.),lin_(hr,.40,.80)) if LIZ else math_(nt,'MULTIPLY',math_(nt,'MULTIPLY',lin_(hg,1.05,.36),lin_(hr,.40,.80)),lin_(hb,.56,.72)); v=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(q,v.inputs[0]); nt.links.new(sh,v.inputs[3]); q=v.outputs[0]
        bu=no(nt,'ShaderNodeBump'); bu.inputs['Distance'].default_value=.002 if LIZ else .0009; nt.links.new(math_(nt,'MULTIPLY',math_(nt,'LESS_THAN',kind,2.),1. if LIZ else .5),bu.inputs['Strength']); nt.links.new(lin_(hg,1. if LIZ else .7,0.),bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
        ear=math_(nt,'MULTIPLY',math_(nt,'MULTIPLY',lt(1),math_(nt,'LESS_THAN',kind,2.)),w.outputs[1]); q=mix(nt,ear,q,sk); q=mix(nt,math_(nt,'MULTIPLY',math_(nt,'SUBTRACT',ear,1.),.985),q,(0,0,0)); q=mix(nt,lt(2),q,(.05,.04,.03)); a=no(nt,'ShaderNodeVertexColor',layer_name='Coat'); q=mix(nt,lt(3),q,(0,0,0)); 
        z=no(nt,'ShaderNodeMix',data_type='RGBA'); nt.links.new(lt(3),z.inputs[0]); nt.links.new(q,z.inputs[6]); nt.links.new(a.outputs[0],z.inputs[7]); q=mix(nt,lt(4),z.outputs[2],(.6,.6,.6)); 
        if LIZ:      # horn: the colour of the scales it stands on, darker and smoother to its tip
            hn=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(coat(nt,.5),hn.inputs[0]); nt.links.new(lin_(w.outputs[1],-.62,.92),hn.inputs[3]); q=mix(nt,lt(8),q,hn.outputs[0])
            # the frill's thin skin: KinArtCommandlet.cpp's web
            thin_=[min(1.,x*1.5*.7+y*.3) for x,y in zip(k3('base'),k3('fill'))]
            we_=no(nt,'ShaderNodeSeparateColor'); nt.links.new(tex(nt,'out/T_KinWeb.png',uv='Strands').outputs[0],we_.inputs[0]); ve,wg,th=we_.outputs[:3]; wc=mix(nt,.55,coat(nt,.5),thin_); wc=mix(nt,math_(nt,'MULTIPLY',soft_(nt,w.outputs[1],.80,1.),.55),wc,k3('spot')); wc=mix(nt,math_(nt,'MULTIPLY',ve,.85),wc,[x*y for x,y in zip(thin_,(.26,.085,.07))])
            vs=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(wc,vs.inputs[0]); nt.links.new(lin_(th,1.30,.28),vs.inputs[3]); WEB=(vs.outputs[0],lin_(th,-.40,.52)); q=mix(nt,lt(9),q,vs.outputs[0]); wb=no(nt,'ShaderNodeBump'); wb.inputs['Distance'].default_value=.0006; nt.links.new(lt(9),wb.inputs['Strength']); nt.links.new(wg,wb.inputs['Height']); nt.links.new(bu.outputs[0],wb.inputs['Normal']); WB=wb.outputs[0]
        nt.links.new(q,b.inputs['Base Color']); nt.links.new(mix(nt,lt(2),(.45,.45,.45) if LIZ else (.6,.6,.6),(.25,.25,.25)),b.inputs['Roughness'])
        if LIZ:      # light comes through it from behind
            nt.links.new(WB,b.inputs['Normal']); tl=no(nt,'ShaderNodeBsdfTranslucent'); tc=mix(nt,.20,WEB[0],(.80,.26,.10)); vs=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(tc,vs.inputs[0]); vs.inputs[3].default_value=1.5; nt.links.new(vs.outputs[0],tl.inputs[0]); mx=no(nt,'ShaderNodeMixShader'); nt.links.new(math_(nt,'MULTIPLY',lt(9),WEB[1]),mx.inputs[0]); nt.links.new(b.outputs[0],mx.inputs[1]); nt.links.new(tl.outputs[0],mx.inputs[2]); nt.links.new(mx.outputs[0],next(n for n in nt.nodes if n.type=='OUTPUT_MATERIAL').inputs[0])
w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; nt=w.node_tree; e=nt.nodes.new('ShaderNodeTexEnvironment'); e.image=bpy.data.images.load(os.path.abspath('hdr/mossy_forest.hdr')); nt.links.new(e.outputs[0],nt.nodes['Background'].inputs[0])
def area(p,t,size,en,col):
    l=bpy.data.lights.new('a','AREA'); l.energy=en; l.size=size; l.color=col; o=bpy.data.objects.new('a',l); o.location=p; o.rotation_euler=(Vector(p)-Vector(t)).to_track_quat('Z','Y').to_euler(); s.collection.objects.link(o)
A=Vector(Z['c'])+Vector((0,.03,-.06)); area((A[0]-1.1,A[1]-1.5,A[2]+1),A,.8,40,(1,.95,.88)); area((A[0]+1.4,A[1]+.7,A[2]+.8),A,.9,30,(.85,.92,1))
s.render.engine='CYCLES'; s.cycles.samples=32; s.cycles.use_denoising=True; s.cycles.transparent_max_bounces=24; s.view_settings.view_transform='AgX'; s.view_settings.exposure=.1; s.render.resolution_x,s.render.resolution_y=800,900
cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera=cam; cam.data.lens=85; cam.data.clip_start=.02
V=dict(face=(-32,1,.85,A),bust=(20,2,1.5,A),far=(20,2,10.,A-Vector((0,0,.6))),back=(150,5,2.6,A-Vector((0,0,.5))),full=(25,3,4.6,Vector((0,0,.85))))
for n in views.split(','):
    y,p,d,at=V[n]; y,p=math.radians(y),math.radians(p); q=Vector((math.sin(y)*math.cos(p),-math.cos(y)*math.cos(p),math.sin(p))); cam.location=Vector(at)+q*d; cam.rotation_euler=q.to_track_quat('Z','Y').to_euler(); s.render.filepath=out+'_'+n+'.png'; bpy.ops.render.render(write_still=True)
