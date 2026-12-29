import bpy,json,sys,math,numpy as np
from mathutils import Vector
J=json.load(open(sys.argv[-1]+'/jobs.json')); F=np.load(sys.argv[-1]+'/faces.npy')
for j in J:
    bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene; p=np.load(j['p'])
    me=bpy.data.meshes.new('m'); me.from_pydata(p.tolist(),[],[list(dict.fromkeys(f)) for f in F.tolist()]); me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool)); o=bpy.data.objects.new('m',me); sc.collection.objects.link(o)
    if j.get('sub',1): m=o.modifiers.new('s','SUBSURF'); m.levels=m.render_levels=j.get('sub',1)
    mt=bpy.data.materials.new('c'); mt.use_nodes=True; b=mt.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(.33,.35,.14,1); b.inputs['Roughness'].default_value=.45; me.materials.append(mt)
    v=j['view']; yaw,pit={'front':(0,0),'side':(90,0),'back':(180,0)}.get(v,v) if isinstance(v,str) else v
    a,e=math.radians(yaw),math.radians(pit); d=Vector((-math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e))) if v!='side' else Vector((1,0,0))
    if v!='side' and yaw: pass
    right=Vector((0,0,1)).cross(d).normalized(); 
    c=right*j['centre'][0]+Vector((0,0,1))*j['centre'][1]+(Vector((0,j.get('mid',0),0)) if v not in('side',) else Vector())
    cam=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera=cam; cam.data.type='ORTHO'; w,h=j['size']; cam.data.ortho_scale=max(w,h)/j['scale']; cam.location=c+d*5; cam.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler()
    k=max(w,h)/j['scale']
    for (x,y,z),en in(((-.7,.9,1.1),38),((1.2,.3,.8),14),((0,-.6,1.),5)):
        q=bpy.data.lights.new('l','AREA'); q.energy=en*k*k; q.size=k*.7; lo=bpy.data.objects.new('l',q); sc.collection.objects.link(lo); L=(right*x+Vector((0,0,1))*y+d*z)*k*1.3; lo.location=c+L; lo.rotation_euler=L.to_track_quat('Z','Y').to_euler()
    w_=bpy.data.worlds.new('w'); sc.world=w_; w_.use_nodes=True; w_.node_tree.nodes['Background'].inputs[1].default_value=.22; w_.node_tree.nodes['Background'].inputs[0].default_value=(.9,.95,1,1)
    r=sc.render; r.engine='CYCLES'; sc.cycles.samples=8; sc.cycles.use_denoising=True; r.film_transparent=True; r.resolution_x,r.resolution_y=w,h; r.filepath=j['out']; r.image_settings.file_format='PNG'; r.image_settings.color_mode='RGBA'; sc.view_settings.view_transform='Standard'
    bpy.ops.render.render(write_still=True)
print('CLAYDONE')
