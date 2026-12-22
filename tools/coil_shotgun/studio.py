"""Shared studio: same lights, lens and film for this gun and Astra's."""
import bpy, os
from mathutils import Vector
W = os.environ.get('COIL_WORK', os.path.expanduser('~/work/'))
VIEWS = {'side': ((125,-1500,65),(125,0,65),1080,(1600,680),True), 'front': ((1050,-1150,480),(185,0,80),1010,(1600,900)), 'left': ((900,1250,420),(140,0,80),950,(1600,900)),
 'mid': ((520,-420,260),(330,0,130),320), 'muz': ((980,-260,230),(545,0,130),215), 'cell': ((330,-420,60),(140,0,0),270), 'top': ((-330,-250,420),(20,0,180),250), 'recv': ((238,-313,184),(60,-18,115),300), 'stock': ((-510,-247,165),(-273,0,88),283)}


def setup(samples=24):
    s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.samples = samples; s.cycles.use_denoising = True; s.cycles.max_bounces = 5; s.render.use_persistent_data = True
    s.view_settings.view_transform = 'AgX'; s.view_settings.look = 'AgX - Medium High Contrast'; s.render.fps = 30
    s.world = bpy.data.worlds.new('w'); s.world.use_nodes = True; s.world.node_tree.nodes['Background'].inputs[0].default_value = (.055, .065, .08, 1)
    def light(p, w, h, e, c):
        l = bpy.data.lights.new('l', 'AREA'); l.shape = 'RECTANGLE'; l.size = w; l.size_y = h; l.energy = e; l.color = c
        o = bpy.data.objects.new('l', l); s.collection.objects.link(o); o.location = p; o.rotation_euler = (Vector((.1, 0, .1))-o.location).to_track_quat('-Z', 'Y').to_euler()
    for a in [((-.28,-.54,1.25),1.25,.56,34,(1,.93,.85)), ((.78,-1,.16),.58,.95,16,(.75,.86,1)), ((-.35,.7,.69),1.3,.21,49,(.78,.9,1)), ((-1,.1,.25),.54,.46,10,(1,.77,.54)), ((.9,.9,.5),.8,.8,18,(.8,.9,1)), ((1.2,-.35,.9),.5,.5,9,(1,.95,.88))]: light(*a)
    c = bpy.data.cameras.new('c'); cam = bpy.data.objects.new('c', c); s.collection.objects.link(cam); s.camera = cam; c.clip_start = .005


def shot(name, p, t, w, dim=(1280, 800), ortho=False, scale=1.):
    s = bpy.context.scene; cam = s.camera; c = cam.data; p, t = Vector(p)*.001, Vector(t)*.001
    cam.location = p; cam.rotation_euler = (t-p).to_track_quat('-Z', 'Y').to_euler(); c.type = 'ORTHO' if ortho else 'PERSP'; c.ortho_scale = w*.001; c.lens = 36*(p-t).length*1000/w
    s.render.resolution_x, s.render.resolution_y = int(dim[0]*scale), int(dim[1]*scale); s.render.image_settings.file_format = 'PNG'; s.render.filepath = name; bpy.ops.render.render(write_still=True)


def stage(v, power=5.):
    "brightness of the four glow slots: one number, or a dict Glow1..Glow3, GlowCell"
    for g in ('Glow1', 'Glow2', 'Glow3', 'GlowCell'):
        m = bpy.data.materials.get('Gun_CoilShotgun_'+g)
        if m: m.node_tree.nodes['Principled BSDF'].inputs['Emission Strength'].default_value = power*(v[g] if isinstance(v, dict) else v)
