"""Dump a creator body for the armour maker: rest points, weights, body-shape morphs, bones; in the kit's frame (x forward, y left)."""
import bpy,sys,numpy as np,json
src,out=sys.argv[sys.argv.index('--')+1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
rig=next(o for o in bpy.data.objects if o.type=='ARMATURE')
print([ (o.name,len(o.data.vertices)) for o in bpy.data.objects if o.type=='MESH'])
b=next(o for o in bpy.data.objects if o.type=='MESH' and ('anatomy_body' in o.name or o.name.endswith('_body')))
W=b.matrix_world; R=np.array(W.to_3x3())
def kit(p): return np.stack([-p[:,1],p[:,0],p[:,2]],1)
def co(d):
    a=np.empty(len(d)*3,np.float32); d.foreach_get('co',a); return a.reshape(-1,3)
v=co(b.data.vertices)@R.T+np.array(W.translation)
b.data.calc_loop_triangles()
tri=np.array([t.vertices[:] for t in b.data.loop_triangles])
bones=[x.name for x in rig.data.bones]
gi={g.index:bones.index(g.name) for g in b.vertex_groups if g.name in bones}
w=np.zeros((len(v),len(bones)),np.float32)
for x in b.data.vertices:
    for g in x.groups:
        if g.group in gi: w[x.index,gi[g.group]]=g.weight
K=b.data.shape_keys; names=[];D=[]
if K:
    base=co(K.key_blocks[0].data)
    for k in K.key_blocks[1:]:
        d=(co(k.data)-base)@R.T
        if np.abs(d).max()>2e-4: names.append(k.name); D.append(kit(d))
M=rig.matrix_world
heads=np.array([M@x.head_local for x in rig.data.bones]); tails=np.array([M@x.tail_local for x in rig.data.bones])
np.savez_compressed(out,v=kit(v),tri=tri,w=w,bones=bones,parents=[bones.index(x.parent.name) if x.parent else -1 for x in rig.data.bones],heads=kit(heads),tails=kit(tails),morphs=names,D=np.array(D,np.float32))
print('BODY',v.min(0),v.max(0),len(v),len(names),names[:200],bones, W, rig.matrix_world)
