import bpy,sys,numpy as np
which=sys.argv[-1]
bpy.ops.wm.open_mainfile(filepath=f'/home/user/kin/{which}.blend')
rig=next(o for o in bpy.data.objects if o.type=='ARMATURE')
want=dict(body='anatomy_body',eyes='high-poly',teeth='teeth_base',lash='eyelashes',brow='eyebrow')
D={}
for k,s in want.items():
    o=next(o for o in bpy.data.objects if o.type=='MESH' and s in o.name); me=o.data; n=len(me.vertices)
    M=np.array(o.matrix_world)
    def co(d):
        a=np.empty(n*3,'f4'); d.foreach_get('co',a); return a.reshape(-1,3)@M[:3,:3].T.astype('f4')+M[:3,3].astype('f4')
    kb=me.shape_keys.key_blocks
    B=co(kb[0].data); D[k+'_co']=B
    D[k+'_keys']=np.array([x.name for x in kb][1:])
    D[k+'_d']=np.stack([co(x.data)-B for x in kb[1:]]).astype('f4')
    ls=np.empty(len(me.polygons),int); me.polygons.foreach_get('loop_total',ls)
    lv=np.empty(len(me.loops),int); me.loops.foreach_get('vertex_index',lv)
    uv=np.empty(len(me.loops)*2,'f4'); me.uv_layers[0].data.foreach_get('uv',uv)
    D[k+'_ls']=ls; D[k+'_lv']=lv; D[k+'_uv']=uv.reshape(-1,2)
    W=np.zeros((n,len(o.vertex_groups)),'f4')
    for v in me.vertices:
        for g in v.groups: W[v.index,g.group]=g.weight
    D[k+'_w']=W; D[k+'_g']=np.array([g.name for g in o.vertex_groups])
D['bones']=np.array([b.name for b in rig.data.bones]); R=np.array(rig.matrix_world)
D['bh']=np.array([(rig.matrix_world@b.head_local)[:] for b in rig.data.bones]); D['bt']=np.array([(rig.matrix_world@b.tail_local)[:] for b in rig.data.bones])
np.savez(f'/home/user/kin/{which}.npz',**D)
if which=='CreatorFemale': print('KEYS',' '.join(D['body_keys']))
print('sizes',{k:v.shape for k,v in D.items()})
