import bpy,json,numpy as np,math,sys
from mathutils import Vector
C=json.load(open(sys.argv[sys.argv.index('--')+1])); D=np.load(C['data'],allow_pickle=True); T=C['tex']
def mat(name):
    m=bpy.data.materials.new(name); m.use_nodes=True; return m,m.node_tree,m.node_tree.nodes['Principled BSDF']
def img(t,path,noncol=False):
    n=t.nodes.new('ShaderNodeTexImage'); n.image=bpy.data.images.load(path); n.interpolation='Cubic'
    if noncol: n.image.colorspace_settings.name='Non-Color'
    return n
def mesh(name,p,f,m,uv=None,col=None,sub=0):
    me=bpy.data.meshes.new(name); me.from_pydata(p.tolist(),[],f); me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool))
    if uv is not None: l=me.uv_layers.new(name='uv'); l.data.foreach_set('uv',np.asarray(uv,'f4').ravel())
    if col is not None: a=me.color_attributes.new('col','FLOAT_COLOR','POINT'); a.data.foreach_set('color',np.c_[col,np.ones(len(col))].astype('f4').ravel())
    o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o); me.materials.append(m)
    if sub: s=o.modifiers.new('s','SUBSURF'); s.levels=s.render_levels=sub; s.uv_smooth='NONE'
    return o
bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene
m,t,b=mat('skin'); c=img(t,T+'/colour.png'); t.links.new(c.outputs[0],b.inputs['Base Color']); r=img(t,T+'/rough.png',True); t.links.new(r.outputs[0],b.inputs['Roughness'])
n=img(t,T+'/normal.png',True); s=t.nodes.new('ShaderNodeSeparateColor'); k=t.nodes.new('ShaderNodeCombineColor'); inv=t.nodes.new('ShaderNodeMath'); inv.operation='SUBTRACT'; inv.inputs[0].default_value=1
t.links.new(n.outputs[0],s.inputs[0]); t.links.new(s.outputs[0],k.inputs[0]); t.links.new(s.outputs[1],inv.inputs[1]); t.links.new(inv.outputs[0],k.inputs[1]); t.links.new(s.outputs[2],k.inputs[2]); nm=t.nodes.new('ShaderNodeNormalMap'); nm.inputs[0].default_value=C.get('bump',1.); t.links.new(k.outputs[0],nm.inputs[1]); t.links.new(nm.outputs[0],b.inputs['Normal'])
b.inputs['Subsurface Weight'].default_value=.06; b.inputs['Subsurface Radius'].default_value=(.008,.004,.002); b.inputs['Subsurface Scale'].default_value=1; b.inputs['Specular IOR Level'].default_value=.38
F=[list(dict.fromkeys(f)) for f in D['faces'].tolist()]; mesh('body',D['p'],F,m,D['uv'],sub=1)
def cornea():
    m=bpy.data.materials.new('cornea'); m.use_nodes=True; t=m.node_tree; t.nodes.clear(); N=t.nodes.new; o=N('ShaderNodeOutputMaterial'); g=N('ShaderNodeBsdfRefraction'); g.inputs['IOR'].default_value=1.33; g.inputs['Roughness'].default_value=0; s=N('ShaderNodeBsdfGlossy'); s.inputs['Roughness'].default_value=.03; f=N('ShaderNodeFresnel'); f.inputs['IOR'].default_value=1.4
    a=N('ShaderNodeMixShader'); t.links.new(f.outputs[0],a.inputs[0]); t.links.new(g.outputs[0],a.inputs[1]); t.links.new(s.outputs[0],a.inputs[2]); T_=N('ShaderNodeBsdfTransparent'); T_.inputs[0].default_value=(.97,.97,.97,1); lp=N('ShaderNodeLightPath'); mx=N('ShaderNodeMath'); mx.operation='MAXIMUM'; t.links.new(lp.outputs['Is Shadow Ray'],mx.inputs[0]); t.links.new(lp.outputs['Is Diffuse Ray'],mx.inputs[1])
    z=N('ShaderNodeMixShader'); t.links.new(mx.outputs[0],z.inputs[0]); t.links.new(a.outputs[0],z.inputs[1]); t.links.new(T_.outputs[0],z.inputs[2]); t.links.new(z.outputs[0],o.inputs[0]); return m
def small(q):
    m=bpy.data.materials.new('pieces'); m.use_nodes=True; t=m.node_tree; t.nodes.clear(); N=t.nodes.new; o=N('ShaderNodeOutputMaterial'); c=N('ShaderNodeVertexColor'); c.layer_name='col'; k=N('ShaderNodeVertexColor'); k.layer_name='ag'; sp=N('ShaderNodeSeparateColor'); t.links.new(k.outputs[0],sp.inputs[0]); d=N('ShaderNodeBsdfDiffuse'); t.links.new(c.outputs[0],d.inputs[0]); T_=N('ShaderNodeBsdfTransparent'); a=N('ShaderNodeMixShader'); t.links.new(sp.outputs[0],a.inputs[0]); t.links.new(T_.outputs[0],a.inputs[1]); t.links.new(d.outputs[0],a.inputs[2])
    s=N('ShaderNodeBsdfGlossy'); s.inputs['Roughness'].default_value=.10; f=N('ShaderNodeFresnel'); f.inputs['IOR'].default_value=1.45; mu=N('ShaderNodeMath'); mu.operation='MULTIPLY'; t.links.new(f.outputs[0],mu.inputs[0]); t.links.new(sp.outputs[1],mu.inputs[1]); z=N('ShaderNodeMixShader'); t.links.new(mu.outputs[0],z.inputs[0]); t.links.new(a.outputs[0],z.inputs[1]); t.links.new(s.outputs[0],z.inputs[2]); t.links.new(z.outputs[0],o.inputs[0]); return m
for i in range(int(D['parts'])):
    q=D['part%d'%i].item()
    if q['mat'] in('cornea','pieces'):
        o=mesh(q['mat'],q['p'],[list(f) for f in q['faces']],cornea() if q['mat']=='cornea' else small(q),col=q['col'],sub=q.get('sub',0))
        if 'alpha' in q: a=o.data.color_attributes.new('ag','FLOAT_COLOR','POINT'); a.data.foreach_set('color',np.c_[q['alpha'],q['gloss'],0*q['gloss'],0*q['gloss']+1].astype('f4').ravel())
        o.visible_shadow=q['mat']!='pieces'; continue
    m,t,b=mat(q['mat']); a=t.nodes.new('ShaderNodeVertexColor'); a.layer_name='col'; t.links.new(a.outputs[0],b.inputs['Base Color']); b.inputs['Roughness'].default_value=q['rough']; b.inputs['Coat Weight'].default_value=q.get('coat',0); b.inputs['Coat Roughness'].default_value=.05
    if q.get('sss'): b.inputs['Subsurface Weight'].default_value=.3; b.inputs['Subsurface Radius'].default_value=(.004,.003,.002); b.inputs['Subsurface Scale'].default_value=1
    if q.get('grain'):
        bn=t.nodes.new('ShaderNodeBump'); no=t.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=q['grain']; bn.inputs['Distance'].default_value=.0004; t.links.new(no.outputs[0],bn.inputs['Height']); t.links.new(bn.outputs[0],b.inputs['Normal'])
    mesh(q['mat'],q['p'],[list(f) for f in q['faces']],m,col=q['col'],sub=q.get('sub',0))
def hair(H,rr,colour):
    cu=bpy.data.hair_curves.new('h'); cu.add_curves([H.shape[1]]*len(H)); cu.attributes['position'].data.foreach_set('vector',H.astype('f4').ravel()); ra=cu.attributes.get('radius') or cu.attributes.new('radius','FLOAT','POINT'); ra.data.foreach_set('value',rr.astype('f4').ravel()); o=bpy.data.objects.new('h',cu); sc.collection.objects.link(o)
    m=bpy.data.materials.new('hair'); m.use_nodes=True; t=m.node_tree; t.nodes.clear(); h=t.nodes.new('ShaderNodeBsdfHairPrincipled'); h.parametrization='COLOR'; h.inputs['Color'].default_value=(*colour,1); h.inputs['Roughness'].default_value=.38; h.inputs['Radial Roughness'].default_value=.5; ou=t.nodes.new('ShaderNodeOutputMaterial'); t.links.new(h.outputs[0],ou.inputs[0]); cu.materials.append(m)
if 'hair' in D.files and len(D['hair']): hair(D['hair'],D['hairr'] if 'hairr' in D.files else np.tile(np.linspace(1,.35,D['hair'].shape[1])*7e-5,(len(D['hair']),1)),D['haircol'])
for i in range(20):
    if 'hair%d'%i in D.files: hair(D['hair%d'%i],D['hairr%d'%i],D['haircol%d'%i])
w_=bpy.data.worlds.new('w'); sc.world=w_; w_.use_nodes=True; w_.node_tree.nodes['Background'].inputs[1].default_value=C.get('sky',.30); w_.node_tree.nodes['Background'].inputs[0].default_value=(1,1,1,1)
for i,j in enumerate(C['views']):
    v=j['view']; yaw,pit={'front':(0,0),'side':(90,0),'back':(180,0)}.get(v,v) if isinstance(v,str) else v
    a,e=math.radians(yaw),math.radians(pit); d=Vector((-math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e))) if v!='side' else Vector((1,0,0)); right=Vector((0,0,1)).cross(d).normalized()
    c=right*j['centre'][0]+Vector((0,0,1))*j['centre'][1]; w,h=j['size']; k=max(w,h)/j['scale']; cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera=cam; cam.data.type='ORTHO'; cam.data.ortho_scale=k; cam.location=c+d*5; cam.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); L=[]
    kk=2.0
    for (x,y,z),en in C.get('lights',[((-.45,1.0,1.0),40),((.8,.6,.7),13),((0,-.3,1.2),3)]):
        q=bpy.data.lights.new('l','AREA'); q.energy=en*kk*kk*C.get('light',1); q.size=kk*.55; lo=bpy.data.objects.new('l',q); sc.collection.objects.link(lo); V=(right*x+Vector((0,0,1))*y+d*z)*kk*1.3; lo.location=Vector((0,0,c.z))+V; lo.rotation_euler=V.to_track_quat('Z','Y').to_euler(); L.append(lo)
    r=sc.render; r.engine='CYCLES'; sc.cycles.samples=C.get('samples',24); sc.cycles.use_denoising=True; r.film_transparent=True; r.resolution_x,r.resolution_y=int(w),int(h); r.resolution_percentage=int(100*j.get('k',1)); r.filepath=j['out']; r.image_settings.file_format='OPEN_EXR' if j['out'].endswith('exr') else 'PNG'; r.image_settings.color_mode='RGBA'; sc.view_settings.view_transform='Standard'; sc.cycles.max_bounces=6
    bpy.ops.render.render(write_still=True)
    for o in L: bpy.data.objects.remove(o)
print('RENDERDONE')
