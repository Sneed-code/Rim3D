"""What the player sees: a gun before the eyes, by the game's own rule, drawn in the cloud (Blender, CPU).
python3 look.py Gun_AssaultRifle hip aim fire reload --out sheet.jpg [--size 640 360] [--spp 8] [--side]
Shots: hip aim half walk sprint fire firing drawn wall down up; tactical:<s> empty:<s> cycle:<s>; film:tactical[:0.15] = a frame every 0.15 s; pull:<0..1> a bow's string; tactical empty cycle = the middle of every step."""
import argparse, os, sys, glob, math
import numpy as np
import fp
from fp import *
from cast import who
import bpy, rend
from mathutils import Matrix
UP='/mnt/user-data/uploads/Rim3D_Codex/_backlog/'
def glb(gun):
    k=gun.replace('Gun_','',1)
    c=[f'{UP}../{gun}/{gun}.glb',f'{UP}{gun}/{gun}/{gun}.glb']+glob.glob(f'{UP}../_claude_concord/models/*/{gun}.glb')+sorted(glob.glob(f'{UP}**/{gun}/{gun}.glb',recursive=True))+sorted(glob.glob(f'{UP}**/{gun}.glb',recursive=True))+sorted(glob.glob(f'{UP}**/{k}.glb',recursive=True))
    return next(p for p in c if os.path.exists(p))
def bones_of(names,all_): return {b for b in all_ for n in names if b==n or (n.endswith('_') and b.startswith(n))}
TOGUN=np.diag([100.,-100.,100.])
def boxof(gun,name):
    """The box of one named mesh of a model, in the gun's frame, read from the file alone."""
    import json, struct
    with open(glb(gun),'rb') as f: f.seek(12); n=struct.unpack('<I4s',f.read(8))[0]; j=json.loads(f.read(n))
    node=next(x for x in j['nodes'] if x.get('name')==name and 'mesh' in x); t=np.array(node.get('translation',[0,0,0]),float); q=node.get('rotation',[0,0,0,1]); a=[j['accessors'][p['attributes']['POSITION']] for p in j['meshes'][node['mesh']]['primitives']]
    c=np.array([[A['min'],A['max']] for A in a]); lo,hi=c[:,0].min(0),c[:,1].max(0); v=np.array([[x,y,z] for x in(lo[0],hi[0]) for y in(lo[1],hi[1]) for z in(lo[2],hi[2])])*np.array(node.get('scale',[1,1,1]))@fp.quat(q).T+t
    v=np.stack([v[:,0],-v[:,2],v[:,1]],1)@TOGUN.T; return np.array([v.min(0),v.max(0)])
class Gun:
    """Astra's model cut into its moving parts, in the gun's own frame."""
    def __init__(s,gun,picture=2048):
        s.name=gun; s.rest_={}; before=set(bpy.data.objects); acts=set(bpy.data.actions); bpy.ops.import_scene.gltf(filepath=glb(gun)); new=[o for o in bpy.data.objects if o not in before]
        if '/uploads/' in glb(gun) and '_claude_concord' in glb(gun):  # these lie along glTF's z; the game's import turns them along x
            for o in [o for o in new if not o.parent]: o.matrix_world=Matrix.Rotation(math.pi/2,4,'Z')@o.matrix_world
            bpy.context.view_layer.update()
        for o in new:
            if o.name.startswith('Gauntlet_L'): o.location=(0,.34,0)  # as the game's own file of the pair has it
        rig=next((o for o in new if o.type=='ARMATURE'),None); mesh=[o for o in new if o.type=='MESH' and 'Icosphere' not in o.name]
        main=[o for o in mesh if rig and any(m.type=='ARMATURE' for m in o.modifiers)] or [o for o in mesh if not any(o.name.endswith(x) for x in('_Casing','_Mag','_MagEmpty','_Round'))]
        R=RELOADS.get(gun,{}); P=R.get('parts',{}); s.parts={}; dg=None
        for i in bpy.data.images:
            if i.size[0]>picture and i.users: i.scale(picture,int(picture*i.size[1]/i.size[0]))
        def freeze(sel,clip=None,at=0.):
            """The verts and faces of these bones as they are at a moment of a clip."""
            if rig:
                if clip:
                    a=next((x for x in bpy.data.actions if x not in acts and (x.name==clip or x.name.startswith(clip+'_') or x.name.endswith('_'+clip) or x.name.split('.')[0]==clip)),None)
                    rig.animation_data_create(); rig.animation_data.action=a
                    if a and a.slots: rig.animation_data.action_slot=a.slots[0]
                    bpy.context.scene.frame_set(0); f=at*bpy.context.scene.render.fps; bpy.context.scene.frame_set(int(f),subframe=f-int(f))
                else:
                    if rig.animation_data: rig.animation_data.action=None
                    for b in rig.pose.bones: b.matrix_basis=Matrix()
                bpy.context.view_layer.update()
            out=[]
            for o in main:
                e=o.evaluated_get(bpy.context.evaluated_depsgraph_get()); me=bpy.data.meshes.new_from_object(e); me.transform(o.matrix_world)
                if sel is not None:
                    names=[g.name for g in o.vertex_groups]; own=np.array([bool(v.groups) and names[max(v.groups,key=lambda g:g.weight).group] in sel for v in o.data.vertices])
                    import bmesh; b=bmesh.new(); b.from_mesh(me); b.verts.ensure_lookup_table(); bmesh.ops.delete(b,geom=[v for v in b.verts if not own[v.index]],context='VERTS'); b.to_mesh(me); b.free()
                if len(me.polygons): out.append(me)
            return out
        allb=[b.name for b in rig.data.bones] if rig else []; used=set(); hide=bones_of(['JamCasing'],allb)
        for n,bs in P.items():
            own=bones_of(bs,allb)-used; used|=own; cut=R.get('pose',{}).get(n); s.add(n,freeze(own,**(cut or {})))
        s.add('',freeze(set(allb)-used-hide if rig else None))
        if gun in fp.BOWS:  # its string bends and its arrow leaves
            main_=main
            for n in('String','Arrow'): main=[o for o in main_ if o.name.split('.')[0]==n]; s.add(n,freeze(None))
            for o in s.parts['']: bpy.data.objects.remove(o,do_unlink=True)
            main=[o for o in main_ if o.name.split('.')[0] not in('String','Arrow')]; s.add('',freeze(None))
        for o in new: bpy.data.objects.remove(o,do_unlink=True)
    def add(s,n,meshes):
        s.parts[n]=[]
        for me in meshes: o=bpy.data.objects.new(f'{s.name}{n}',me); rend.sc.collection.objects.link(o); s.parts[n].append(o)
    def verts(s,n=None):
        """All points and triangles in the gun's frame (cm)."""
        V=[];F=[];k=0
        for m,os_ in s.parts.items():
            if n is not None and m not in n: continue
            for o in os_:
                o.data.calc_loop_triangles(); v=np.zeros(len(o.data.vertices)*3); o.data.vertices.foreach_get('co',v); f=np.zeros(len(o.data.loop_triangles)*3,int); o.data.loop_triangles.foreach_get('vertices',f); V.append(v.reshape(-1,3)@TOGUN.T); F.append(f.reshape(-1,3)[:,::-1]+k); k+=len(V[-1])
        return np.concatenate(V),np.concatenate(F)
    def set(s,d,moved):
        G=np.eye(4); G[:3,:3]=(TOBL*100)@d.gunturn@(TOBL*100); G[:3,3]=TOBL@d.gunat
        for n,obs in s.parts.items():
            p,q,on=moved.get(n,(np.zeros(3),np.eye(3),n not in RELOADS.get(s.name,{}).get('pose',{}))); M=np.eye(4); M[:3,:3]=(TOBL*100)@q@(TOBL*100); M[:3,3]=TOBL@p
            if n=='String' and s.name in fp.BOWS:
                for o in obs:
                    if n not in s.rest_: v=np.zeros(len(o.data.vertices)*3); o.data.vertices.foreach_get('co',v); s.rest_[n]=v.reshape(-1,3)
                    v=s.rest_[n].copy(); z=v[:,2]; m=fp.nock(s.name)[2]/100; v[:,0]-=d.pull/100*np.where(z>m,(z.max()-z)/(z.max()-m),(z-z.min())/(m-z.min())); o.data.vertices.foreach_set('co',v.ravel()); o.data.update()
            for o in obs: o.matrix_world=Matrix((G@M).tolist()); o.hide_render=not on
class Stage:
    def __init__(s,w,h,spp,fov=85):
        rend.start(w,h,spp); s.sc=rend.sc; rend.sc.render.image_settings.quality=93
        bpy.ops.mesh.primitive_plane_add(size=60,location=(0,0,-1.66)); bpy.context.object.data.materials.append(rend.flat('ground',(.20,.17,.13)))
        for o in list(bpy.data.lights): bpy.data.lights.remove(o)
        bg=next(x for x in rend.sc.world.node_tree.nodes if x.type=='BACKGROUND'); bg.inputs[0].default_value=(.50,.60,.74,1); bg.inputs[1].default_value=.75
        l=bpy.data.lights.new('sun','SUN'); l.energy=3.4; l.angle=.03; l.color=(1,.94,.86); o=bpy.data.objects.new('sun',l); o.rotation_euler=(math.radians(38),math.radians(-24),math.radians(20)); rend.sc.collection.objects.link(o)
        c=bpy.data.cameras.new('eye'); s.eye=bpy.data.objects.new('eye',c); rend.sc.collection.objects.link(s.eye); c.clip_start=.02; c.sensor_width=36; s.eye.rotation_euler=(math.pi/2,0,-math.pi/2); s.fov(fov); rend.sc.camera=s.eye
        c=bpy.data.cameras.new('side'); c.lens=30; s.side=bpy.data.objects.new('side',c); rend.sc.collection.objects.link(s.side); s.side.location=(.75,1.5,.25)
        from mathutils import Vector
        s.side.rotation_euler=(Vector((.22,0,-.18))-Vector(s.side.location)).to_track_quat('-Z','Y').to_euler()
        c=bpy.data.cameras.new('near'); c.lens=50; c.clip_start=.02; s.near=bpy.data.objects.new('near',c); rend.sc.collection.objects.link(s.near)
    def at_hand(s,d,hand,way):
        """Close to a hand (0 the left one), from `way` in the gun's frame."""
        from mathutils import Vector
        p=d.off[0] if hand==0 else d.gunturn.T@(d.arm[1].wrist-d.gunat)+np.array([5,0,0]); b=TOBL@(d.gunat+d.gunturn@p); c=TOBL@(d.gunat+d.gunturn@(p+np.array(way,float))); s.near.location=c
        s.near.rotation_euler=(Vector(b-c)).to_track_quat('-Z','Y').to_euler(); return s.near
    def fov(s,f): s.eye.data.lens=18/math.tan(math.radians(f)/2)
def show(stage,gun,fig,body,d,path,side=False,head=False):
    D,X=pose(d,body); vs=skin(body,D,X); hd=body.setdefault('headw',[p['W'][:,[I['head']]].sum(1)>.5 for p in body['parts']])
    for o,v,w,p in zip(fig.o,vs,hd,body['parts']):
        if not side: v[w]=v[w].mean(0) if w.any() else 0; v[w]+=[-.2,0,-.1]
        o.hide_render=not side and p['name'] in('low-poly','eyebrow001') or (not side and p['name'].startswith(('short','bob','pony'))); o.data.vertices.foreach_set('co',v.astype('f4').ravel()); o.data.update()
    gun.set(d,parts(d,gun.name)); stage.sc.camera=(stage.at_hand(d,*side) if isinstance(side,tuple) else stage.side) if side else stage.eye; rend.shot(path)
    if not side and d.dot.any(): lit(path,d.dot)
def lit(path,c):
    """The sight's dot, as DrawCrosshair of ProtagonistSubsystem.cpp lays it over the middle."""
    from PIL import Image, ImageDraw
    i=Image.open(path).convert('RGB'); w,h=i.size; k=4; r=h/1080; z=int(14*r*k)+k; g=i.crop((w//2-z//k,h//2-z//k,w//2+z//k,h//2+z//k)); m=Image.new('L',(g.width*k,g.height*k)); q=ImageDraw.Draw(m); C=tuple(int(255*x) for x in c); x=m.width/2
    for R,a in((9,36),(6,80),(3.4,255)): q.ellipse([x-R*r*k,x-R*r*k,x+R*r*k,x+R*r*k],fill=a)
    i.paste(Image.new('RGB',g.size,C),(w//2-z//k,h//2-z//k),m.resize(g.size,Image.LANCZOS)); i.save(path,quality=93)
KICK=lambda gun:(fp.field(gun,'recoil') or 1)
def shots(view,names,stage=None):
    """(label, what to draw) for each name."""
    for n in names:
        view.reload=None; view.settle(60)
        if n.startswith('film:'):  # film:tactical[:every]
            q=n.split(':'); ev=float(q[2]) if len(q)>2 else .15; T=view.load(q[1])+.15; now=0; nx=.05
            while now<T:
                d=view.step(1/60); now+=1/60
                if now>=nx: nx+=ev; yield f"{q[1]} {now:.2f} {(d.r['st'].get('hand') or '') if d.r else ''}",d
        elif n.startswith('pull:'): yield n,view.settle(aim=1,pull=float(n[5:]))
        elif ':' in n: p,t=n.split(':'); t=float(t); view.load(p); yield n,run(view,t)
        elif n in Reload.PLANS:
            r=Reload(view.gun,n); t=0
            if not r.steps: continue
            view.load(n); at=[]
            for st in r.steps: at.append((t+st['s']*(.5 if st.get('hand')!='away' else .5),st)); t+=st['s']
            now=0; d=None
            for x,st in at:
                while now<x: d=view.step(1/60); now+=1/60
                yield f"{n} {x:.2f} {st.get('hand')} {st.get('clip') or ''}",d
        elif n=='hip': yield n,view.settle()
        elif n=='aim': yield n,view.settle(aim=1)
        elif n=='half': yield n,view.settle(aim=.5)
        elif n=='walk': yield n,view.settle(100,speed=3)
        elif n=='sprint': yield n,view.settle(100,speed=7,sprint=1)
        elif n=='down': yield n,view.settle(pitch=-55)
        elif n=='up': yield n,view.settle(pitch=55)
        elif n=='drawn': yield n,view.settle(drawn=.5)
        elif n=='wall': yield n,view.settle(room=45)
        elif n=='turn': yield n,view.settle(yaw=150)
        elif n=='fire': view.settle(); view.step(1/60,shots=1); yield n,view.settle(3)
        elif n=='firing':
            view.settle(); k=0
            for i in range(90): d=view.step(1/60,shots=int(i%6==0))
            yield n,d
def run(view,t):
    d=None; now=0
    while now<=t: d=view.step(1/60); now+=1/60
    return d
def sheet(files,labels,out,cols=3):
    from PIL import Image, ImageDraw
    im=[Image.open(f) for f in files]; w,h=im[0].size; r=math.ceil(len(im)/cols); S=Image.new('RGB',(w*cols,h*r))
    for i,(a,l) in enumerate(zip(im,labels)): d=ImageDraw.Draw(a); d.line([(w//2-7,h//2),(w//2+7,h//2)],fill=(255,255,255)); d.line([(w//2,h//2-7),(w//2,h//2+7)],fill=(255,255,255)); d.text((8,6),l,fill=(255,255,255)); S.paste(a,(i%cols*w,i//cols*h))
    S.save(out,quality=90)
if __name__=='__main__':
    a=argparse.ArgumentParser(); a.add_argument('gun'); a.add_argument('shots',nargs='+'); a.add_argument('--out',default='/tmp/look.jpg'); a.add_argument('--size',type=int,nargs=2,default=(640,360)); a.add_argument('--spp',type=int,default=8); a.add_argument('--fov',type=float,default=85); a.add_argument('--aimfov',type=float,default=52); a.add_argument('--threads',type=int,default=0); a.add_argument('--side',action='store_true'); a.add_argument('--hand',choices=['off','main'],help='instead: close to that hand from the near side, the far side, below and ahead'); a.add_argument('--body',default='man'); a.add_argument('--cols',type=int,default=3); o=a.parse_args()
    defs(); st=Stage(*o.size,o.spp,o.fov); st.sc.render.threads_mode='FIXED' if o.threads else 'AUTO'; st.sc.render.threads=o.threads or 4; body=who(o.body); fig=rend.Fig(body); g=Gun(o.gun); v=View(o.gun,body); fs=[];ls=[]
    if o.hand: o.cols=4
    for l,d in shots(v,o.shots):
        if o.hand:
            for way in((-14,-38,10),(6,40,-4),(8,-14,-38),(38,-16,6)):
                f=f'{fp.WORK}/{os.getpid()}_{len(fs)}.jpg'; show(st,g,fig,body,d,f,(0 if o.hand=='off' else 1,way)); fs.append(f); ls.append(f'{o.gun} {l} {o.body}')
            continue
        st.fov(o.fov+(o.aimfov-o.fov)*d.aim*fp.zoom(o.gun))
        for sd in((False,True) if o.side else (False,)):
            f=f'{fp.WORK}/{os.getpid()}_{len(fs)}.jpg'; show(st,g,fig,body,d,f,sd); fs.append(f); ls.append(f'{o.gun} {l}' if not sd else f'short {d.arm[0].short:.1f} {d.arm[1].short:.1f} wrist {d.arm[0].bent:.0f} {d.arm[1].bent:.0f}')
    sheet(fs,ls,o.out,o.cols); print(o.out)
