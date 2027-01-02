"""recorded motions on the draconids' own skeleton: each of the clip's bones laid on ours by direction. blender-free part: turns(name,frame)"""
import numpy as np,sys,os
from lib import *
MIX=dict(pelvis='Hips',spine_01='Spine',spine_02='Spine1',spine_03='Spine2',neck_01='Neck',head='Head'); 
for s,S in(('_l','Left'),('_r','Right')):
    MIX.update({'clavicle'+s:S+'Shoulder','upperarm'+s:S+'Arm','lowerarm'+s:S+'ForeArm','hand'+s:S+'Hand','thigh'+s:S+'UpLeg','calf'+s:S+'Leg','foot'+s:S+'Foot','ball'+s:S+'ToeBase'})
    for f in('thumb','index','middle','ring','pinky'):
        for i in(1,2,3): MIX[f'{f}_0{i}{s}']=f'{S}Hand{f.capitalize()}{i}'
def extract(names,src='/mnt/project-files/Mocap/clean',out='/home/user/drac/clips'):
    import bpy; os.makedirs(out,exist_ok=True)
    for n in names:
        bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=f'{src}/{n}/{n}.fbx'); a=next(o for o in bpy.data.objects if o.type=='ARMATURE'); f0,f1=map(int,a.animation_data.action.frame_range); nm=[b.name.split(':')[-1] for b in a.pose.bones]; W=a.matrix_world.to_3x3().normalized(); R0=np.array([np.array(W@b.bone.matrix_local.to_3x3()) for b in a.pose.bones]); H0=np.array([np.array(a.matrix_world@b.bone.head_local) for b in a.pose.bones]); R=[];P=[]; fr=np.linspace(f0,f1,9)[:-1].astype(int)
        for f in fr: bpy.context.scene.frame_set(int(f)); R.append([np.array((W@b.matrix.to_3x3()).normalized()) for b in a.pose.bones]); P.append([np.array(a.matrix_world@b.head) for b in a.pose.bones])
        np.savez(f'{out}/{n}.npz',n=nm,R=R,P=P,R0=R0,H0=H0); print(n,f0,f1,flush=True)
def frame3(a,b): x=unit(a); z=unit(np.cross(x,b)); return np.stack([x,np.cross(z,x),z],1)
def turns_of(Bd,name,k):
    z=np.load(f'/home/user/drac/clips/{name}.npz'); ix={n:i for i,n in enumerate(z['n'])}; H=z['H0']; J=Bd.B; T={}; nxt=dict(NEXT,foot='ball',clavicle='upperarm')
    for b,m in MIX.items():
        if m not in ix: continue
        i=ix[m]; D=z['R'][k][i]@z['R0'][i].T; base,sd=(b[:-2],b[-2:]) if b[-2:] in('_l','_r') else (b,''); A=np.eye(3)
        flat=lambda v:np.array([v[0],v[1],0.])
        if base in('foot','ball'): A=rot(flat(J['ball'+sd]-J['foot'+sd]),flat(H[ix[MIX['ball'+sd]]]-H[ix[MIX['foot'+sd]]]))      # soles flat in both
        elif base in nxt: A=rot(J[nxt[base]+sd]-J[b],H[ix[MIX[nxt[base]+sd]]]-H[i])
        elif base=='hand': A=frame3(H[ix[MIX['middle_01'+sd]]]-H[i],H[ix[MIX['index_01'+sd]]]-H[ix[MIX['pinky_01'+sd]]])@frame3(J['middle_01'+sd]-J[b],J['index_01'+sd]-J['pinky_01'+sd]).T
        elif '_0' in base and sd:
            j=int(base[-1]); q=base[:-1]; a_,b_=(j,j+1) if j<3 else (2,3); A=frame3(H[ix[MIX[f'{q}{b_}{sd}']]]-H[ix[MIX[f'{q}{a_}{sd}']]],H[ix[MIX['index_01'+sd]]]-H[ix[MIX['pinky_01'+sd]]])@frame3(J[f'{q}{b_}{sd}']-J[f'{q}{a_}{sd}'],J['index_01'+sd]-J['pinky_01'+sd]).T
        T[b]=D@A
    return T
if __name__=='__main__': extract(sys.argv[1:])
