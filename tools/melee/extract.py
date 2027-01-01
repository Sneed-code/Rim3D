import bpy,numpy as np,sys,os
OUT='/root/work/pair/clips'
for f in sys.argv[sys.argv.index('--')+1:]:
    n=os.path.basename(f)[:-4]
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.context.scene.render.fps=30
    bpy.ops.import_scene.fbx(filepath=f,use_anim=True)
    a=next(o for o in bpy.data.objects if o.type=='ARMATURE'); f0,f1=(int(round(x)) for x in a.animation_data.action.frame_range)
    for o in list(bpy.data.objects):
        if o.type=='MESH': bpy.data.objects.remove(o)
    names=[b.name.split(':')[-1] for b in a.pose.bones]
    N=a.matrix_world.to_3x3().normalized()
    R0=np.array([np.array(N@b.bone.matrix_local.to_3x3()) for b in a.pose.bones]); H0=np.array([np.array(a.matrix_world@b.bone.head_local) for b in a.pose.bones])
    P=[];R=[]
    for q in range(f0,f1+1):
        bpy.context.scene.frame_set(q)
        P.append([list(a.matrix_world@b.head) for b in a.pose.bones]); R.append([np.array((N@b.matrix.to_3x3()).normalized()) for b in a.pose.bones])
    np.savez(f'{OUT}/{n}.npz',names=names,P=np.array(P,'f4'),R=np.array(R,'f4'),R0=R0,H0=H0)
