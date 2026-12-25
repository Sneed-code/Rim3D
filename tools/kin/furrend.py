import bpy,sys,json,numpy as np,math
from mathutils import Vector
J=json.load(open(sys.argv[-1])); bpy.ops.wm.read_factory_settings(use_empty=True); s=bpy.context.scene; Z=np.load(J['npz'],allow_pickle=True)
s.render.engine='CYCLES'; s.cycles.samples=J.get('spp',40); s.cycles.use_denoising=(J.get('dn',False) or __import__('os').environ.get('DN')=='1'); s.cycles.denoiser='OPENIMAGEDENOISE'; s.cycles.max_bounces=6; s.cycles.use_adaptive_sampling=True; s.cycles.adaptive_threshold=.06
s.cycles_curves.shape='RIBBONS'; s.cycles_curves.subdivisions=2; s.render.use_persistent_data=True
s.view_settings.view_transform='AgX'; s.view_settings.exposure=J.get('exp',0.0)
# Hair by hair on the raw shapes: for shaping only. What anyone else is shown comes from preview.sh, the game's own mesh.
s.render.use_stamp=True; s.render.use_stamp_note=True; s.render.stamp_note_text='SHAPING STUDY, NOT THE GAME: use preview.sh'
for k_ in('date','time','render_time','frame','camera','scene','filename','memory','hostname','lens','marker','sequencer_strip','frame_range'): setattr(s.render,'use_stamp_'+k_,False)
w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; nt=w.node_tree; bg=nt.nodes['Background']
tc=nt.nodes.new('ShaderNodeTexCoord'); sepn=nt.nodes.new('ShaderNodeSeparateXYZ'); rp=nt.nodes.new('ShaderNodeValToRGB'); rp.color_ramp.elements[0].color=(.05,.06,.05,1); rp.color_ramp.elements[1].color=(.55,.66,.8,1); rp.color_ramp.elements[0].position=.35; rp.color_ramp.elements[1].position=.8
mr=nt.nodes.new('ShaderNodeMapRange'); mr.inputs[1].default_value=-1; nt.links.new(tc.outputs['Generated'],sepn.inputs[0]); nt.links.new(sepn.outputs[2],mr.inputs[0]); nt.links.new(mr.outputs[0],rp.inputs[0]); nt.links.new(rp.outputs[0],bg.inputs[0]); bg.inputs[1].default_value=J.get('sky',.55)
s.render.film_transparent=False
def area(p,t,size,e,col):
    l=bpy.data.lights.new('a','AREA'); l.energy=e; l.size=size; l.shape='DISK'; l.color=col; o=bpy.data.objects.new('a',l); o.location=p; o.rotation_euler=(Vector(p)-Vector(t)).to_track_quat('Z','Y').to_euler(); s.collection.objects.link(o)
A=J['at']; lk=J.get('light',1)
area((A[0]-1.1,A[1]-1.5,A[2]+1.0),A,.34,55*lk,(1,.95,.88)); area((A[0]+1.4,A[1]+.7,A[2]+.8),A,.9,34*lk,(.85,.92,1)); area((A[0]+1.3,A[1]-1.4,A[2]+.1),A,.42,12*lk,(.8,.88,1)); area((A[0]-1.2,A[1]+1.0,A[2]+.5),A,.8,16*lk,(1,.9,.8))
if J.get('catch'): area((A[0]-.45,A[1]-1.5,A[2]+J['catch']),A,.11,13*lk,(1,.97,.92))
if J.get('hdri'):
    e=nt.nodes.new('ShaderNodeTexEnvironment'); e.image=bpy.data.images.load(__import__('os').path.abspath(J['hdri'])); mp=nt.nodes.new('ShaderNodeMapping'); mp.inputs['Rotation'].default_value[2]=math.radians(J.get('hrot',0)); nt.links.new(tc.outputs['Generated'],mp.inputs[0]); nt.links.new(mp.outputs[0],e.inputs[0]); nt.links.new(e.outputs[0],bg.inputs[0]); bg.inputs[1].default_value=J.get('hs',1.)
if J.get('ground'):
    me=bpy.data.meshes.new('g'); me.from_pydata([(-60,-60,0),(60,-60,0),(60,60,0),(-60,60,0)],[],[(0,1,2,3)]); o=bpy.data.objects.new('g',me); s.collection.objects.link(o); m=bpy.data.materials.new('g'); m.use_nodes=True; b=m.node_tree.nodes['Principled BSDF']; b.inputs['Roughness'].default_value=.9; me.materials.append(m); t2=m.node_tree
    gc=t2.nodes.new('ShaderNodeTexCoord'); gm=t2.nodes.new('ShaderNodeMapping'); gm.inputs['Scale'].default_value=(.6,.6,.6); t2.links.new(gc.outputs['Object'],gm.inputs[0])
    # the ground ends in the picture's own forest floor, not in a line
    xy=t2.nodes.new('ShaderNodeVectorMath'); xy.operation='LENGTH'; t2.links.new(gc.outputs['Object'],xy.inputs[0]); nz=t2.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value=1.3; nz.inputs['Detail'].default_value=8; ad=t2.nodes.new('ShaderNodeMath'); ad.operation='MULTIPLY_ADD'; ad.inputs[1].default_value=2.4; t2.links.new(nz.outputs[0],ad.inputs[0]); t2.links.new(xy.outputs['Value'],ad.inputs[2]); mr2=t2.nodes.new('ShaderNodeMapRange'); mr2.inputs[1].default_value=3.0; mr2.inputs[2].default_value=5.2; mr2.inputs[3].default_value=1; mr2.inputs[4].default_value=0; t2.links.new(ad.outputs[0],mr2.inputs[0]); t2.links.new(mr2.outputs[0],b.inputs['Alpha'])
    for f_,k_ in(('hdr/ground_c.jpg','c'),('hdr/ground_n.jpg','n')):
        im=t2.nodes.new('ShaderNodeTexImage'); im.image=bpy.data.images.load(__import__('os').path.abspath(f_)); t2.links.new(gm.outputs[0],im.inputs[0])
        if k_=='c': t2.links.new(im.outputs[0],b.inputs['Base Color'])
        else: im.image.colorspace_settings.name='Non-Color'; nn=t2.nodes.new('ShaderNodeNormalMap'); t2.links.new(im.outputs[0],nn.inputs[1]); t2.links.new(nn.outputs[0],b.inputs['Normal'])
def attr(nt,name): a=nt.nodes.new('ShaderNodeAttribute'); a.attribute_name=name; return a
for n,q in J['meshes'].items():
    v=Z[n+'_v']; f=Z[n+'_f']; me=bpy.data.meshes.new(n); me.from_pydata(v.tolist(),[],[list(map(int,x)) for x in f]); me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool))
    o=bpy.data.objects.new(n,me); s.collection.objects.link(o); m=bpy.data.materials.new(n); m.use_nodes=True; b=m.node_tree.nodes['Principled BSDF']; nt=m.node_tree
    if q.get('glass'):      # the wet dome of an eye: mirrors by the angle it is seen at, clear otherwise
        nt=m.node_tree; nt.nodes.clear(); o_=nt.nodes.new('ShaderNodeOutputMaterial'); mx=nt.nodes.new('ShaderNodeMixShader'); fr=nt.nodes.new('ShaderNodeFresnel'); fr.inputs[0].default_value=1.33; tr_=nt.nodes.new('ShaderNodeBsdfTransparent'); gl=nt.nodes.new('ShaderNodeBsdfGlossy'); gl.inputs['Roughness'].default_value=.03; gl.inputs['Color'].default_value=(.22,.22,.22,1); cl_=nt.nodes.new('ShaderNodeMath'); cl_.operation='MINIMUM'; cl_.inputs[1].default_value=.10; nt.links.new(fr.outputs[0],cl_.inputs[0]); nt.links.new(cl_.outputs[0],mx.inputs[0]); nt.links.new(tr_.outputs[0],mx.inputs[1]); nt.links.new(gl.outputs[0],mx.inputs[2]); nt.links.new(mx.outputs[0],o_.inputs[0]); me.materials.append(m); continue
    b.inputs['Roughness'].default_value=q.get('rough',.5); b.inputs['Base Color'].default_value=(*q.get('col',(.1,.1,.1)),1)
    if 'spec' in q: b.inputs['Specular IOR Level'].default_value=q['spec']
    if 'coat' in q: b.inputs['Coat Weight'].default_value=q['coat']; b.inputs['Coat Roughness'].default_value=.03
    if 'sss' in q: b.inputs['Subsurface Weight'].default_value=q['sss']; b.inputs['Subsurface Scale'].default_value=.004
    if n+'_c' in Z: me.attributes.new('c','FLOAT_COLOR','POINT').data.foreach_set('color',np.c_[Z[n+'_c'],np.ones(len(v))].astype('f4').ravel()); nt.links.new(attr(nt,'c').outputs['Color'],b.inputs['Base Color'])
    if n+'_r' in Z: me.attributes.new('r','FLOAT','POINT').data.foreach_set('value',Z[n+'_r'].astype('f4')); nt.links.new(attr(nt,'r').outputs['Fac'],b.inputs['Roughness'])
    if n+'_uv' in Z:
        u=me.uv_layers.new(name='uv'); u.data.foreach_set('uv',Z[n+'_uv'].astype('f4').ravel())
        im=nt.nodes.new('ShaderNodeTexImage'); im.image=bpy.data.images.load(q['tex']); src=im.outputs['Color']
        if 'tint' in q: mx=nt.nodes.new('ShaderNodeMix'); mx.data_type='RGBA'; mx.blend_type='MULTIPLY'; mx.inputs[0].default_value=1; mx.inputs[7].default_value=(*q['tint'],1); nt.links.new(src,mx.inputs[6]); src=mx.outputs[2]
        nt.links.new(src,b.inputs['Base Color']); nt.links.new(im.outputs['Alpha'],b.inputs['Alpha'])
        if q.get('nrm'): ni=nt.nodes.new('ShaderNodeTexImage'); ni.image=bpy.data.images.load(q['nrm']); ni.image.colorspace_settings.name='Non-Color'; nn=nt.nodes.new('ShaderNodeNormalMap'); nt.links.new(ni.outputs[0],nn.inputs[1]); nt.links.new(nn.outputs[0],b.inputs['Normal'])
        md=o.modifiers.new('s','SUBSURF'); md.levels=md.render_levels=2; md=o.modifiers.new('t','SOLIDIFY'); md.thickness=q.get('thick',.001); md.offset=1
    if q.get('sub'): md=o.modifiers.new('s','SUBSURF'); md.levels=md.render_levels=q['sub']
    if q.get('bump'):
        no=nt.nodes.new('ShaderNodeTexVoronoi'); no.inputs['Scale'].default_value=q['bump']; tx=nt.nodes.new('ShaderNodeTexCoord'); nt.links.new(tx.outputs['Object'],no.inputs['Vector']); bu=nt.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value=q.get('bs',.35); bu.inputs['Distance'].default_value=.0006
        if n+'_b' in Z: me.attributes.new('bs','FLOAT','POINT').data.foreach_set('value',(Z[n+'_b']*q.get('bs',.35)).astype('f4')); nt.links.new(attr(nt,'bs').outputs['Fac'],bu.inputs['Strength'])
        nt.links.new(no.outputs['Distance'],bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
    me.materials.append(m)
for n,q in J.get('hair',{}).items():
    P=Z[n+'_p']; k,np_,_=P.shape; hc=bpy.data.hair_curves.new(n); hc.add_curves([np_]*k); hc.attributes['position'].data.foreach_set('vector',P.reshape(-1,3).astype('f4').ravel())
    t=np.linspace(0,1,np_); R=(q.get('rad',.00004)*(1-t**2*.92))[None]*np.ones((k,1)); 
    if n+'_w' in Z: R=R*Z[n+'_w'][:,None]
    ra=hc.attributes.get('radius') or hc.attributes.new('radius','FLOAT','POINT'); ra.data.foreach_set('value',R.astype('f4').ravel())
    hc.attributes.new('hc','FLOAT_COLOR','CURVE').data.foreach_set('color',np.c_[Z[n+'_c'],np.ones(k)].astype('f4').ravel())
    o=bpy.data.objects.new(n,hc); s.collection.objects.link(o); m=bpy.data.materials.new(n); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear(); out=nt.nodes.new('ShaderNodeOutputMaterial'); h=nt.nodes.new('ShaderNodeBsdfHairPrincipled'); h.parametrization='COLOR'
    h.inputs['Roughness'].default_value=q.get('rough',.33); h.inputs['Radial Roughness'].default_value=.45; h.inputs['Random Roughness'].default_value=.15; h.inputs['Coat'].default_value=0; h.inputs['IOR'].default_value=q.get('ior',1.32)
    nt.links.new(attr(nt,'hc').outputs['Color'],h.inputs['Color']); nt.links.new(h.outputs[0],out.inputs[0]); hc.materials.append(m)
cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera=cam; cam.data.lens=J.get('lens',85); cam.data.clip_start=.02
s.render.resolution_x,s.render.resolution_y=J.get('res',[800,800])
s.render.resolution_percentage=int(__import__('os').environ.get('PC','100'))
for n,vw in J['views'].items():
    yaw,pitch=vw[:2]; at=Vector(vw[3] if len(vw)>3 else A); dist=vw[2] if len(vw)>2 else J['dist']; y,p=math.radians(yaw),math.radians(pitch); d=Vector((math.sin(y)*math.cos(p),-math.cos(y)*math.cos(p),math.sin(p)))
    cam.location=at+d*dist; cam.rotation_euler=d.to_track_quat('Z','Y').to_euler(); s.render.filepath=J['out']+'_'+n+'.png'; bpy.ops.render.render(write_still=True)
