# rend.py scene.json : {"meshes":[{npz,v,f,...}]...}
import bpy,sys,json,numpy as np,math
from mathutils import Vector
J=json.load(open(sys.argv[-1])); s=bpy.context.scene
bpy.ops.wm.read_factory_settings(use_empty=True); s=bpy.context.scene
Z=np.load(J['npz'],allow_pickle=True)
s.render.engine='CYCLES'; s.cycles.samples=J.get('spp',16); s.cycles.use_denoising=True; s.cycles.max_bounces=3
w=bpy.data.worlds.new('w'); s.world=w; w.color=(.4,.4,.43)
for rot,e in(((.9,.1,-.7),2.8),((1.1,0,1.2),1.0)):
    l=bpy.data.objects.new('s',bpy.data.lights.new('s','SUN')); l.data.energy=e; l.data.angle=.1; l.rotation_euler=rot; s.collection.objects.link(l)
for n,c in J['meshes'].items():
    me=bpy.data.meshes.new(n); me.from_pydata(Z[n+'_v'].tolist(),[],[list(f) for f in Z[n+'_f']]); me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool))
    o=bpy.data.objects.new(n,me); s.collection.objects.link(o)
    m=bpy.data.materials.new(n); m.use_nodes=True; b=m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(*c[:3],1); b.inputs['Roughness'].default_value=.55
    if n+'_c' in Z:
        me.attributes.new('c','FLOAT_COLOR','POINT').data.foreach_set('color',np.c_[Z[n+'_c'],np.ones(len(Z[n+'_c']))].astype('f4').ravel())
        a=m.node_tree.nodes.new('ShaderNodeAttribute'); a.attribute_name='c'; m.node_tree.links.new(a.outputs['Color'],b.inputs['Base Color'])
    if J.get('wire') and n==J['wire']:
        wn=m.node_tree.nodes.new('ShaderNodeWireframe'); wn.inputs[0].default_value=.0002; mx=m.node_tree.nodes.new('ShaderNodeMix'); mx.data_type='RGBA'; mx.inputs[6].default_value=(*c[:3],1); mx.inputs[7].default_value=(.02,.02,.02,1)
        m.node_tree.links.new(wn.outputs[0],mx.inputs[0]); m.node_tree.links.new(mx.outputs[2],b.inputs['Base Color'])
    me.materials.append(m)
cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera=cam; cam.data.lens=85
if 'ortho' in J: cam.data.type='ORTHO'; cam.data.ortho_scale=J['ortho']
s.render.resolution_x,s.render.resolution_y=J.get('res',[600,600])
for n,(yaw,pitch) in J['views'].items():
    y,p=math.radians(yaw),math.radians(pitch); d=Vector((math.sin(y)*math.cos(p),-math.cos(y)*math.cos(p),math.sin(p)))
    cam.location=Vector(J['at'])+d*J['dist']; cam.rotation_euler=d.to_track_quat('Z','Y').to_euler()
    s.render.filepath=J['out']+'_'+n+'.png'; bpy.ops.render.render(write_still=True)
