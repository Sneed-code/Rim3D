import bpy, sys, os, math, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
W = os.path.expanduser('~/work/'); BASE = W+'astra/Gun_ChainShotgun/Gun_ChainShotgun/Gun_ChainShotgun.glb'
bpy.ops.wm.read_factory_settings(use_empty=True)
import base, shape
a = base.cut(BASE)
COL = dict(olive=(.10,.105,.085,0,.55), blued=(.035,.045,.06,1,.38), steel=(.42,.41,.39,1,.32), bolt=(.35,.33,.3,1,.35), chrome=(.6,.6,.6,1,.15), copper=(.65,.29,.13,1,.3), graphite=(.03,.03,.032,.3,.5), ceramic=(.62,.60,.54,0,.35), polymer=(.028,.028,.03,0,.6), stipple=(.03,.03,.03,0,.8), rubber=(.02,.02,.02,0,.8), scorch=(.02,.02,.022,.8,.5), amber=(.85,.27,.02,0,.45), fin=(.25,.13,.07,1,.4), braid=(.05,.05,.05,.4,.6), cable=(.4,.1,.02,0,.5), glass=(.6,.8,.9,0,.05), screen=(.01,.012,.015,0,.12), glow=(.1,.5,.9,0,.4))
def mats():
    M = {}
    for k, (r, g, b, m, q) in COL.items():
        x = bpy.data.materials.new(k); x.use_nodes = True; p = x.node_tree.nodes['Principled BSDF']
        p.inputs['Base Color'].default_value = (r, g, b, 1); p.inputs['Metallic'].default_value = m; p.inputs['Roughness'].default_value = q
        if k == 'glow': p.inputs['Emission Color'].default_value = (.15, .62, 1, 1); p.inputs['Emission Strength'].default_value = .8
        if k == 'glass': p.inputs['Transmission Weight'].default_value = 1
        M[k] = x
    return M
M = mats()
def objs():
    out = []
    for i, (b, m, v, f) in enumerate(shape.build()):
        me = bpy.data.meshes.new(f'{b}.{m}.{i}'); me.from_pydata((v*.001).tolist(), [], f.tolist()); me.polygons.foreach_set('use_smooth', [True]*len(f))
        me.materials.append(M[m]); o = bpy.data.objects.new(me.name, me); bpy.context.collection.objects.link(o); o['bone'] = b; out.append(o)
    bpy.context.view_layer.update(); bpy.ops.object.select_all(action='DESELECT')
    for o in out: o.select_set(True)
    bpy.context.view_layer.objects.active = out[0]; bpy.ops.object.shade_smooth_by_angle(angle=.6); return out
O = objs()
print('TRIS new', sum(len(o.data.polygons) for o in O), 'astra', len(a.data.polygons))
from collections import Counter; C=Counter()
for o in O: C[o.name.split('.')[1]]+=len(o.data.polygons)
print('TRIS',C.most_common(12))
s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.samples = 16; s.cycles.use_denoising = True; s.cycles.max_bounces = 5
s.view_settings.view_transform = 'AgX'; s.view_settings.look = 'AgX - Medium High Contrast'
s.world = bpy.data.worlds.new('w'); s.world.color = (.10, .115, .14); s.world.use_nodes = True; s.world.node_tree.nodes['Background'].inputs[0].default_value = (.10, .115, .14, 1)
def light(p, w, h, e, c):
    l = bpy.data.lights.new('l', 'AREA'); l.shape = 'RECTANGLE'; l.size = w; l.size_y = h; l.energy = e; l.color = c
    o = bpy.data.objects.new('l', l); s.collection.objects.link(o); o.location = p; o.rotation_euler = (Vector((.1, 0, .1))-o.location).to_track_quat('-Z', 'Y').to_euler()
light((-.28,-.54,1.25),1.25,.56,34,(1,.93,.85)); light((.78,-1,.16),.58,.95,16,(.75,.86,1)); light((-.35,.7,.69),1.3,.21,49,(.78,.9,1)); light((-1,.1,.25),.54,.46,10,(1,.77,.54)); light((.9,.9,.5),.8,.8,20,(.8,.9,1))
c = bpy.data.cameras.new('c'); cam = bpy.data.objects.new('c', c); s.collection.objects.link(cam); s.camera = cam; c.clip_start = .005
def shot(n, p, t, w, dim=(1400, 800), ortho=False):
    p, t = Vector(p)*.001, Vector(t)*.001; cam.location = p; cam.rotation_euler = (t-p).to_track_quat('-Z', 'Y').to_euler()
    c.type = 'ORTHO' if ortho else 'PERSP'; c.ortho_scale = w*.001; c.lens = 36*(p-t).length*1000/w
    s.render.resolution_x, s.render.resolution_y = dim; s.render.filepath = f'{W}r/{n}.png'; bpy.ops.render.render(write_still=True)
V = {'side': ((125,-1500,75),(125,0,75),1060,(1500,620),True), 'front': ((1050,-1150,480),(150,0,85),900), 'left': ((900,1250,420),(150,0,85),930), 'mid': ((520,-420,260),(330,0,130),330), 'muz': ((980,-260,230),(560,0,132),210), 'cell': ((330,-420,60),(150,0,10),290), 'top': ((-330,-250,420),(20,0,180),260)}
for n in (sys.argv[1:] or V): 
    if n in V: shot(n, *V[n])
