"""Cleaned mocap FBX to joint positions and turns: blender -b -P extract.py -- PairHugA PairHugB ..."""
import os, sys
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import bpy, numpy as np
from paths import WORK
CL=os.environ.get('PAIR_CLIPS','/mnt/project-files/Mocap/clean'); os.makedirs(WORK+'/clips',exist_ok=True)
for n in sys.argv[sys.argv.index('--')+1:]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=f'{CL}/{n}/{n}.fbx',use_anim=True)
    a=next(o for o in bpy.data.objects if o.type=='ARMATURE'); f0,f1=(int(round(x)) for x in a.animation_data.action.frame_range)
    for o in list(bpy.data.objects):
        if o.type=='MESH': bpy.data.objects.remove(o)
    W=np.array(a.matrix_world); names=[b.name.split(':')[-1] for b in a.pose.bones]
    R0=np.array([np.array(a.matrix_world.to_3x3().normalized()@b.bone.matrix_local.to_3x3()) for b in a.pose.bones])
    H0=np.array([np.array(a.matrix_world@b.bone.head_local) for b in a.pose.bones])
    P=[];R=[]
    for f in range(f0,f1+1):
        bpy.context.scene.frame_set(f)
        P.append([list(a.matrix_world@b.head) for b in a.pose.bones]); R.append([np.array((a.matrix_world.to_3x3().normalized()@b.matrix.to_3x3()).normalized()) for b in a.pose.bones])
    np.savez(f'{WORK}/clips/{n}.npz',names=names,P=np.array(P,'f4'),R=np.array(R,'f4'),R0=R0,H0=H0)
    print('EX',n,len(P),H0[names.index('Head')],flush=True)
