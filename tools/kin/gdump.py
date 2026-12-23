import bpy,sys,numpy as np
src,out=sys.argv[-2:]
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=src)
D={};k=0;names=[]
for o in bpy.data.objects:
    if o.type!='MESH': continue
    me=o.data;n=len(me.vertices);M=np.array(o.matrix_world)
    def co(d): a=np.empty(n*3,'f4');d.foreach_get('co',a);return a.reshape(-1,3)@M[:3,:3].T+M[:3,3]
    B=co(me.vertices);kb=me.shape_keys.key_blocks if me.shape_keys else [];p='m%d_'%k;k+=1;names.append(o.name)
    D[p+'co']=B;D[p+'keys']=np.array([x.name for x in kb][1:]);D[p+'d']=np.array([co(x.data)-B for x in kb[1:]],'f4') if len(kb)>1 else np.zeros((0,n,3))
    ls=np.empty(len(me.polygons),int);me.polygons.foreach_get('loop_total',ls);lv=np.empty(len(me.loops),int);me.loops.foreach_get('vertex_index',lv);uv=np.empty(len(me.loops)*2,'f4');me.uv_layers[0].data.foreach_get('uv',uv)
    W=np.zeros((n,len(o.vertex_groups)),'f4')
    for v in me.vertices:
        for g in v.groups:W[v.index,g.group]=g.weight
    D.update({p+'ls':ls,p+'lv':lv,p+'uv':uv.reshape(-1,2),p+'w':W,p+'g':np.array([g.name for g in o.vertex_groups])})
    print('G',o.name,n,B.min(0),B.max(0),len(kb),[m.name for m in me.materials],W.sum(1).min())
D['names']=np.array(names);np.savez(out,**D)
