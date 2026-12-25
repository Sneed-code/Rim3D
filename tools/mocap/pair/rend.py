"""A small lit room and people in it (Blender, CPU)."""
import bpy,numpy as np,math,os
from mathutils import Vector
from pose import skin
sc=None
def img(p,cs='sRGB'):
    i=bpy.data.images.load(p,check_existing=True); i.colorspace_settings.name=cs; return i
def start(w,h,smp=16,wall_y=2.2,hdr=False):
    global sc; bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene
    r=sc.render; r.engine='CYCLES'; sc.cycles.samples=smp; sc.cycles.use_denoising=True; sc.cycles.max_bounces=3; r.use_persistent_data=True
    r.resolution_x,r.resolution_y=w,h; r.image_settings.file_format='JPEG'; r.image_settings.quality=92; sc.view_settings.view_transform='AgX'; sc.view_settings.look='AgX - Medium High Contrast'
    W=bpy.data.worlds.new('w'); W.use_nodes=True; sc.world=W; bg=next(x for x in W.node_tree.nodes if x.type=='BACKGROUND'); bg.inputs[0].default_value=(.55,.62,.72,1); bg.inputs[1].default_value=.55
    for loc,en,sz,col in(((-3,-4,4.2),420,2.5,(1,.93,.84)),((4,-2,3.5),160,2,(.8,.9,1)),((0,1.8,3.4),90,1.5,(1,.95,.9))):
        l=bpy.data.lights.new('l','AREA'); l.energy=en; l.size=sz; l.color=col; o=bpy.data.objects.new('l',l); o.location=loc; sc.collection.objects.link(o); o.rotation_euler=(Vector((0,0,.8))-Vector(loc)).to_track_quat('-Z','Y').to_euler()
def flat(name,col,rough=.8,noise=True):
    m=bpy.data.materials.new(name); m.use_nodes=True; n=m.node_tree; b=next(x for x in n.nodes if x.type=='BSDF_PRINCIPLED'); b.inputs['Roughness'].default_value=rough; b.inputs['Base Color'].default_value=(*col,1)
    if noise:
        t=n.nodes.new('ShaderNodeTexNoise'); t.inputs['Scale'].default_value=9; t.inputs['Detail'].default_value=8; r=n.nodes.new('ShaderNodeMix'); r.data_type='RGBA'; r.inputs[6].default_value=(*[c*.75 for c in col],1); r.inputs[7].default_value=(*[min(1,c*1.2) for c in col],1)
        c=n.nodes.new('ShaderNodeTexCoord'); n.links.new(c.outputs['Object'],t.inputs[0]); n.links.new(t.outputs[0],r.inputs[0]); n.links.new(r.outputs[2],b.inputs['Base Color'])
    return m
def room(y=2.4):
    bpy.ops.mesh.primitive_plane_add(size=40); bpy.context.object.data.materials.append(flat('f',(.22,.16,.11)))
    bpy.ops.mesh.primitive_plane_add(size=40,location=(0,y,3),rotation=(math.pi/2,0,0)); bpy.context.object.data.materials.append(flat('w',(.42,.42,.40)))
def cam(at,to,lens=40,ortho=None):
    c=bpy.data.objects.new('c',bpy.data.cameras.new('c')); sc.collection.objects.link(c); c.location=at; c.data.lens=lens
    c.rotation_euler=(Vector(to)-Vector(at)).to_track_quat('-Z','Y').to_euler(); sc.camera=c
def texmat(p):
    d=p['dir']; n=p['name']; m=bpy.data.materials.new(n); m.use_nodes=True; N=m.node_tree; b=next(x for x in N.nodes if x.type=='BSDF_PRINCIPLED')
    f=p.get('tex') or next((d+q for q in(n+'_diffuse.png',n+'.png') if os.path.exists(d+q)),None)
    if f is None: f=next(d+q for q in sorted(os.listdir(d)) if q.endswith('.png'))
    t=N.nodes.new('ShaderNodeTexImage'); t.image=img(f); N.links.new(t.outputs[0],b.inputs['Base Color'])
    if n!='skin' : N.links.new(t.outputs[1],b.inputs['Alpha'])
    b.inputs['Roughness'].default_value=.55 if n=='skin' else .85
    if n=='low-poly': b.inputs['Roughness'].default_value=.15
    nn=d+n+'_normal.png'
    if os.path.exists(nn):
        x=N.nodes.new('ShaderNodeTexImage'); x.image=img(nn,'Non-Color'); y=N.nodes.new('ShaderNodeNormalMap'); N.links.new(x.outputs[0],y.inputs[1]); N.links.new(y.outputs[0],b.inputs['Normal'])
    return m
class Fig:
    def __init__(s,body):
        s.b=body; s.o=[]
        for p in body['parts']:
            me=bpy.data.meshes.new(p['name']); f=p['f']; tri=f[:,3]==f[:,0]
            F=[list(q[:3]) if t else list(q) for q,t in zip(f,tri)]; me.from_pydata(p['v'],[],F); uv=me.uv_layers.new()
            u=np.concatenate([p['tc'][q[:3]] if t else p['tc'][q] for q,t in zip(p['uv'],tri)]); uv.data.foreach_set('uv',u.astype('f4').ravel())
            me.polygons.foreach_set('use_smooth',[True]*len(F)); me.materials.append(texmat(p)); o=bpy.data.objects.new(p['name'],me); sc.collection.objects.link(o)
            if p['name'] not in('low-poly','eyebrow001') and 'short' not in p['name'] and len(p['v'])<6000: 
                x=o.modifiers.new('s','SUBSURF'); x.levels=x.render_levels=1
            s.o.append(o)
    def set(s,D,X):
        for o,v in zip(s.o,skin(s.b,D,X)): o.data.vertices.foreach_set('co',v.astype('f4').ravel()); o.data.update()
def shot(path): sc.render.filepath=path; bpy.ops.render.render(write_still=True)
