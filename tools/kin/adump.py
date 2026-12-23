import bpy,sys,numpy as np
f,obj,out=sys.argv[-3:]
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=f)
arm=[o for o in bpy.data.objects if o.type=='ARMATURE'][0]; arm.data.pose_position='REST'
bpy.context.view_layer.update()
o=bpy.data.objects[obj]; e=o.evaluated_get(bpy.context.evaluated_depsgraph_get()); me=e.to_mesh(); me.calc_loop_triangles()
M=np.array(o.matrix_world); v=np.array([x.co[:] for x in me.vertices])@M[:3,:3].T+M[:3,3]
t=np.array([x.vertices[:] for x in me.loop_triangles]); tl=np.array([x.loops[:] for x in me.loop_triangles])
uv=np.array([x.uv[:] for x in me.uv_layers[0].data])
g=[x.name for x in o.vertex_groups]; W=np.zeros((len(v),len(g)),'f4')
for x in o.data.vertices:
    for q in x.groups: W[x.index,q.group]=q.weight
bn=[b.name for b in arm.data.bones]; bh=np.array([(arm.matrix_world@b.head_local)[:] for b in arm.data.bones]); par=[b.parent.name if b.parent else '' for b in arm.data.bones]
np.savez(out,v=v,t=t,tuv=uv[tl],w=W,g=np.array(g),bn=np.array(bn),bh=bh,par=np.array(par))
for i in bpy.data.images: i.filepath_raw=f'/home/user/kin/{out[:-4]}_{i.name}.png'; i.file_format='PNG'; i.save()
for a,b,c in zip(bn,par,bh):
    if any(s in a.lower() for s in('head','bone0','jaw','ear','eye','tongue','lip','spine.01','neck')): print('B',a,b,c.round(3),(W[:,g.index(a)]>.3).sum() if a in g else 0)
