"""opens the finished file as anybody would, and photographs it (dressed): python3 seeglb.py <glb> <out.jpg> [face|full|eye|bend] ..."""
import bpy,sys,math; from mathutils import Vector
glb,out=sys.argv[1:3]
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=glb); S=bpy.context.scene; ob={o.name:o for o in bpy.data.objects}; a=next(o for o in ob.values() if o.type=='ARMATURE')
assert any(n.startswith('Underwear') for n in ob)
for o in ob.values():
    if o.type=='MESH' and o.data.shape_keys:
        for k in o.data.shape_keys.key_blocks: k.value=0
def covered():
    "the body's hips (and a woman's chest) lie behind cloth from every side they are seen from; no picture otherwise"
    import numpy as np; from mathutils.bvhtree import BVHTree; dg=bpy.context.evaluated_depsgraph_get(); dg.update()
    def tree(os_):
        V,F=[],[]
        for o in os_:
            e=o.evaluated_get(dg); m=e.to_mesh(); m.calc_loop_triangles(); n=len(V); V+=[e.matrix_world@v.co for v in m.vertices]; F+=[[n+i for i in t.vertices] for t in m.loop_triangles]
        return BVHTree.FromPolygons(V,F),V
    cl,_=tree([o for o in ob.values() if o.name.startswith('Underwear')]); bd,V=tree([ob['Body']]); gi={g.index:g.name for g in ob['Body'].vertex_groups}; J=a.pose.bones; wm=a.matrix_world; z=(wm@J['thigh_l'].head).z
    used={i for p in ob['Body'].data.polygons for i in p.vertices}; dom=[max(v.groups,key=lambda g:g.weight) for v in ob['Body'].data.vertices]; dom=[gi[g.group] for g in dom]; dom=[b if i in used else '-' for i,b in enumerate(dom)]; spots=[v for v,b in zip(V,dom) if b=='pelvis' and abs(v.x)<.055 and z-.20<v.z<z+.01]; br=[v for v,b in zip(V,dom) if b.startswith('breast')]
    w=[v for v in ob['Body'].data.vertices]; top=len([o for o in ob.values() if o.name.startswith('Underwear')])>1
    if top:
        zs=(wm@J['spine_03'].head).z; zl=min((o.matrix_world@v.co).z for o in ob.values() if o.name=='Underwear_2' for v in o.data.vertices)+.012; print('cloth on the chest starts',round(zs-zl,3),'under the middle of the chest'); fr=[v for v,b in zip(V,dom) if v.z>zl and b in('spine_03','spine_02') and .05<abs(v.x)<.16 and -.14<v.z-zs<.25]; m=min(v.y for v in fr); spots+=[v for v in fr if v.y<m+.012]
    bad=tot=0
    for dx in(-.05,-.025,0,.025,.05):      # from straight ahead the first thing at the hips is cloth
        for dz in(-.06,-.03,0,.03):
            o=Vector((dx if abs(dx)<.03 or dz>-.04 else dx*.4,-2,z+dz-.03)); h=cl.ray_cast(o,Vector((0,1,0)),4); k=bd.ray_cast(o,Vector((0,1,0)),4); tot+=40; x_=h[0] is None or (k[0] is not None and k[3]<h[3]); bad+=x_; (print('front',dx,dz) if x_ else 0)
    for y in range(-90,91,30):
        d=Vector((math.sin(math.radians(y)),-math.cos(math.radians(y)),.07)).normalized()
        for v in spots:
            if bd.ray_cast(v+d*.0015,d,3)[0] is not None: continue      # the body itself is in front
            tot+=1; x_=cl.ray_cast(v-d*.004,d,3)[0] is None; bad+=x_; (print('spot',y,round(v.x,3),round(v.y,3),round(v.z-z,3)) if x_ else 0)
    print('uncovered spots',bad,'of',tot,len(spots)); return bad==0 and tot>60
full_ok=covered()
if not full_ok and any(not k.startswith(('face','eye','mood')) for k in sys.argv[3:]): print('NOT COVERED: no picture'); sys.exit(1)
S.render.engine='CYCLES'; S.cycles.samples=24; S.cycles.use_denoising=True; S.cycles.max_bounces=4; S.view_settings.view_transform='AgX'
w=bpy.data.worlds.new('w'); S.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.55,.6,.68,1); w.node_tree.nodes['Background'].inputs[1].default_value=.55
bpy.ops.mesh.primitive_plane_add(size=40); g=bpy.data.materials.new('g'); g.use_nodes=True; g.node_tree.nodes['Principled BSDF'].inputs[0].default_value=(.30,.30,.32,1); g.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value=.9; bpy.context.object.data.materials.append(g)
for e,rot,sz in((3.2,(50,0,35),6),(1.2,(60,0,-60),8)): l=bpy.data.lights.new('s','SUN'); l.energy=e; l.angle=math.radians(sz); o=bpy.data.objects.new('s',l); o.rotation_euler=[math.radians(x) for x in rot]; S.collection.objects.link(o)
c=bpy.data.cameras.new('c'); co=bpy.data.objects.new('c',c); S.collection.objects.link(co); S.camera=co
H=a.matrix_world@a.pose.bones['head'].head; T=max((a.matrix_world@a.pose.bones[b].tail).z for b in('head',))
def snap(name,at,d,yaw,lens,size,pitch=4):
    y,p=math.radians(yaw),math.radians(pitch); v=Vector((math.sin(y)*math.cos(p),-math.cos(y)*math.cos(p),math.sin(p))); co.location=at+v*d; co.rotation_euler=(-v).to_track_quat('-Z','Y').to_euler(); c.lens=lens; S.render.resolution_x,S.render.resolution_y=size; S.render.image_settings.file_format='JPEG'; S.render.image_settings.quality=92; S.render.filepath=out.replace('.jpg',f'_{name}.jpg'); bpy.ops.render.render(write_still=True)
for k in sys.argv[3:]:
    if k.startswith('full'): snap(k,Vector((0,.35,H.z*.52)),5.2,float(k[4:] or 35),50,(760,900))
    if k.startswith('back'): pass
    if k.startswith('face'): snap(k,H+Vector((0,-.04,.10)),1.35,float(k[4:] or 40),60,(900,900))
    if k=='pit': snap(k,(a.matrix_world@a.pose.bones['upperarm_r'].head)+Vector((.04,-.05,-.08)),1.1,-10,70,(900,900))
    if k=='hem': snap(k,Vector((0,0,(a.matrix_world@a.pose.bones['thigh_l'].head).z+.05)),2.4,20,60,(700,560))
    if k=='eye':
        e=ob['Eyes']; p=[e.matrix_world@v.co for v in e.data.vertices]; p=[q for q in p if q.x>0]; snap(k,sum(p,Vector())/len(p),.45,62,85,(700,500),3)
    if k=='mood':
        for o in ob.values():
            if o.type=='MESH' and o.data.shape_keys:
                for n,v in(('Face_jawOpen',.7),('Face_noseSneerLeft',1),('Face_noseSneerRight',1),('Look_MuzzleLength',.0)): 
                    if n in o.data.shape_keys.key_blocks: o.data.shape_keys.key_blocks[n].value=v
        snap(k,H+Vector((0,-.04,.08)),1.35,40,60,(900,900))
