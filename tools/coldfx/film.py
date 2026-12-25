"""Draws a cone of cold's film plates: blender -b -P film.py -- <work> <width> <height> <samples> <frames|all> [cam x,y,z] [to x,y,z] [lens]
Frame 0 is where the cast begins; the wind breaks loose BLAST seconds later.
<work> holds ph/ (get.py's free scans), o/ (what people.py and cone left). Writes plates as EXR with depth; comp.py lays the wind over them."""
import sys, os, math, random
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, HERE + '/../mocap/pair']
import bpy, mathutils.noise as mn
from mathutils import Vector, Matrix, Quaternion
import rend as R
from pose import *
from cast import who
a = sys.argv[sys.argv.index('--') + 1:]; WK, W, H, SPP, WHICH = a[0], int(a[1]), int(a[2]), int(a[3]), a[4]
CAM = [float(x) for x in a[5].split(',')] if len(a) > 5 else (5.3, -.9, 1.65); TO = [float(x) for x in a[6].split(',')] if len(a) > 6 else (-.1, 3.2, 1.05); LENS = float(a[7]) if len(a) > 7 else 25
FPS = 24.; BREAK = float(os.environ.get('BREAK', '2.8')); BLAST = float(os.environ.get('BLAST', '.625')); CAUGHT = float(os.environ.get('CAUGHT', '.45')); AHEAD = int(round(BLAST * FPS)); O = os.environ.get('MADE', WK + '/o') + '/'; P = WK + '/ph/'
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; R.sc = s
r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 7; s.cycles.transmission_bounces = 6; s.cycles.diffuse_bounces = 2; s.cycles.glossy_bounces = 2; s.cycles.transparent_max_bounces = 24
s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr')
tc = nt.nodes.new('ShaderNodeTexCoord'); mp = nt.nodes.new('ShaderNodeMapping'); mp.inputs['Rotation'].default_value = (0, 0, math.radians(float(os.environ.get('SKY', '100')))); nt.links.new(tc.outputs['Generated'], mp.inputs[0]); nt.links.new(mp.outputs[0], e.inputs[0]); nt.links.new(e.outputs[0], bg.inputs[0])

# ---- Where frost lies on the ground: from what the wind struck.
FM = bpy.data.images.new('frost', 512, 512, float_buffer=True); FM.colorspace_settings.name = 'Non-Color'
hits = np.loadtxt(O + 'hits.txt'); yy, xx = np.mgrid[0:512, 0:512]; X_ = (xx + .5) / 512 * 12 - 6; Y_ = (yy + .5) / 512 * 12 - 2; fm = np.zeros((512, 512))
for x, y, z, wx, wy, c, t in hits[hits[:, 2] < .15]:
    dx, dy = X_ - x, Y_ - y; al = dx * wx + dy * wy; ac = -dx * wy + dy * wx; fm += c * np.exp(-(al / .55) ** 2 - (ac / .28) ** 2) * .9
fm = .78 * (1 - np.exp(-fm * .8)); FM.pixels.foreach_set(np.stack([fm, fm, fm, np.ones_like(fm)], 2).astype('f4').ravel()); FM.update()
COLD = []  # value nodes: how far the frost has come, 0 to 1


def frosted(m, amount=1., by_map=True, most=.95):
    """Frost over a finished material: white, rough, in patches."""
    N = m.node_tree; L = N.links.new; b = next((x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'), None)
    if b is None: return
    g = N.nodes.new('ShaderNodeNewGeometry'); no = N.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 14 if by_map else 22; no.inputs['Detail'].default_value = 8; no.inputs['Roughness'].default_value = .7; L(g.outputs['Position'], no.inputs['Vector'])
    v = N.nodes.new('ShaderNodeValue'); v.outputs[0].default_value = 0; COLD.append((v, amount))
    if by_map:
        mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / 12, 1 / 12, 1); mp.inputs['Location'].default_value = (.5, 2 / 12, 0); L(g.outputs['Position'], mp.inputs[0]); im = N.nodes.new('ShaderNodeTexImage'); im.image = FM; im.extension = 'CLIP'; L(mp.outputs[0], im.inputs[0])
        q = N.nodes.new('ShaderNodeMath'); q.operation = 'MULTIPLY'; L(im.outputs[0], q.inputs[0]); L(v.outputs[0], q.inputs[1])
        # Never an even sheet: blown thin here, heaped there, drawn out the way the wind went.
        m2 = N.nodes.new('ShaderNodeMapping'); m2.inputs['Scale'].default_value = (3.1, .95, 3); L(g.outputs['Position'], m2.inputs[0]); n2 = N.nodes.new('ShaderNodeTexNoise'); n2.inputs['Scale'].default_value = 1.; n2.inputs['Detail'].default_value = 5; n2.inputs['Roughness'].default_value = .62; L(m2.outputs[0], n2.inputs['Vector'])
        r2 = N.nodes.new('ShaderNodeMapRange'); r2.inputs[1].default_value = .36; r2.inputs[2].default_value = .64; r2.inputs[3].default_value = .12; r2.inputs[4].default_value = 1.12; L(n2.outputs[0], r2.inputs[0]); q2 = N.nodes.new('ShaderNodeMath'); q2.operation = 'MULTIPLY'; L(q.outputs[0], q2.inputs[0]); L(r2.outputs[0], q2.inputs[1]); src = q2.outputs[0]
    else: src = v.outputs[0]
    ad = N.nodes.new('ShaderNodeMath'); ad.operation = 'ADD'; L(src, ad.inputs[0]); L(no.outputs[0], ad.inputs[1]); rm = N.nodes.new('ShaderNodeMapRange'); rm.inputs[1].default_value = .86; rm.inputs[2].default_value = 1.36; rm.inputs[4].default_value = most; L(ad.outputs[0], rm.inputs[0])
    mx = N.nodes.new('ShaderNodeMix'); mx.data_type = 'RGBA'; L(rm.outputs[0], mx.inputs[0]); c = b.inputs['Base Color']
    if c.links: L(c.links[0].from_socket, mx.inputs[6])
    else: mx.inputs[6].default_value = c.default_value
    mx.inputs[7].default_value = (.80, .87, .93, 1); L(mx.outputs[2], c)


def mat(n, sc, k2='tex/'):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); co = N.nodes.new('ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (sc,) * 3; L(co.outputs['Object'], mp.inputs[0])
    def t(k, c):
        x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{k2}{n}_{k}.jpg'); x.image.colorspace_settings.name = c; x.projection = 'BOX'; x.projection_blend = .15; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    L(t('diff', 'sRGB'), b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .6; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


# ---- The place: forest edge, a bit of brick wall, a crate, drums.
gm = mat('brown_mud_leaves_01', .45); frosted(gm)
bpy.ops.mesh.primitive_plane_add(size=300); bpy.context.object.data.materials.append(gm)
random.seed(4)


def load(n):
    b4 = set(bpy.data.objects); mb = set(bpy.data.materials); bpy.ops.import_scene.gltf(filepath=f'{P}{n}/{n}.gltf'); bpy.context.view_layer.update()
    for m in set(bpy.data.materials) - mb: frosted(m)
    return [o for o in bpy.data.objects if o not in b4 and o.type == 'MESH']


def kit(n):
    q = load(n)
    for o in q: o.hide_render = True
    return q


def scatter(objs, n, rad, lo, hi, clear):
    k = 0
    while k < n:
        x, y = random.uniform(-rad, rad), random.uniform(-5, rad + 6)
        if clear(x, y): k += .2; continue
        o0 = random.choice(objs); o = bpy.data.objects.new('p', o0.data); s.collection.objects.link(o); o.location = (x, y, 0); z = random.uniform(lo, hi); o.scale = (z,) * 3; o.rotation_euler = (random.uniform(-.08, .08), random.uniform(-.08, .08), random.uniform(0, 6.3)); k += 1
        if objs in SOFT and abs(x) < 1.9 and .4 < y < 9: BENT.append((o, x, y, o.rotation_euler.to_matrix().to_4x4(), z, random.uniform(0, 6)))


SOFT, BENT = [], []
path = lambda x, y: abs(x - .4 * math.sin(y * .5)) < 1.5 + .5 * mn.noise(Vector((x, y, 3))) and -4 < y < 9
thin = lambda x, y: path(x, y) and random.random() < .86 or mn.noise(Vector((x * .3, y * .3, 7))) < random.uniform(-.5, .2) or math.hypot(x - CAM[0], y - CAM[1]) < .8
G1, G2, FE, RK, SH = kit('grass_medium_01'), kit('grass_medium_02'), kit('fern_02'), kit('rock_moss_set_01'), kit('shrub_02')
SOFT += [G1, G2, FE]; scatter(G1, 3000, 16, .5, 1.2, thin); scatter(G2, 3000, 18, .5, 1.2, thin); scatter(FE, 260, 24, .6, 1.1, lambda x, y: math.hypot(x, y - 3) < 3.6); scatter(RK, 40, 22, .15, .5, lambda x, y: math.hypot(x, y - 3) < 1.8); scatter(SH, 120, 30, .8, 1.6, lambda x, y: math.hypot(x, y - 3) < 6)
for n, c in (('tree_small_02', 60), ('island_tree_02', 60)):
    new = load(n); HM = {o.name: o.matrix_world.copy() for o in new}
    for o in new: o.hide_render = True
    for i in range(c):
        an = random.uniform(0, 6.283); rr = random.uniform(13, 45); z = random.uniform(1.2, 2.3); yaw = random.uniform(0, 6.28)
        if math.hypot(rr * math.cos(an) - CAM[0], 4 + rr * math.sin(an) - CAM[1]) < 7: continue
        for q in new: o = bpy.data.objects.new('t', q.data); s.collection.objects.link(o); o.matrix_world = Matrix.Translation((rr * math.cos(an), 4 + rr * math.sin(an), 0)) @ Matrix.Rotation(yaw, 4, 'Z') @ Matrix.Scale(z, 4) @ HM[q.name]


def put(n, x, y, yaw, z=0, size=None):
    new = load(n); q = [o.matrix_world @ Vector(c) for o in new for c in o.bound_box]; lo = [min(p[k] for p in q) for k in range(3)]; hi = [max(p[k] for p in q) for k in range(3)]
    sc = [size[k] / (hi[k] - lo[k]) for k in range(3)] if size else (1, 1, 1); S = Matrix.Diagonal((*sc, 1))
    for o in new: o.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(yaw, 4, 'Z') @ S @ Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2])) @ o.matrix_world
    return new


things = [l.split() for l in open(os.environ.get('SCENE', WK + '/scene.txt'))]
for t in things:
    if t[0] == 'thing': b = [float(x) for x in t[1:7]]; put('wooden_crate_02', (b[0] + b[3]) / 2, (b[1] + b[4]) / 2, 0, 0, [b[k + 3] - b[k] for k in range(3)])
    if t[0] == 'box' and float(t[6]) > 1.2:  # lower ones only stop the wind: the drum
        b = [float(x) for x in t[1:7]]; bm = mat('red_brick_03', .55); frosted(bm, 0); bpy.ops.mesh.primitive_cube_add(size=1, location=[(b[k] + b[k + 3]) / 2 for k in range(3)]); o = bpy.context.object; o.scale = [b[k + 3] - b[k] for k in range(3)]; bpy.ops.object.transform_apply(location=True, scale=True); o.data.materials.append(bm); q = o.modifiers.new('b', 'BEVEL'); q.width = .012; q.segments = 2
put('barrel_03', 2.95, 6.7, 2.); put('concrete_road_barrier', -3.6, 1.4, 1.5)

# ---- A drum with a fire in it, and light things for the wind to take.
drum = put('Barrel_01', -.5, 2.3, .4, 0, (.58, .58, .88))
for o in drum:
    import bmesh
    b_ = bmesh.new(); b_.from_mesh(o.data); M = o.matrix_world; bmesh.ops.delete(b_, geom=[f for f in b_.faces if (M @ f.calc_center_median()).z > .80 and math.hypot((M @ f.calc_center_median()).x + .5, (M @ f.calc_center_median()).y - 2.3) < .255], context='FACES'); b_.to_mesh(o.data); b_.free(); q = o.modifiers.new('s', 'SOLIDIFY'); q.thickness = .008
em = mat('brown_mud_leaves_01', 3.); N = em.node_tree; pb = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); no = N.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 26; no.inputs['Detail'].default_value = 6; g_ = N.nodes.new('ShaderNodeNewGeometry'); N.links.new(g_.outputs['Position'], no.inputs['Vector'])
GLOW = N.nodes.new('ShaderNodeMapRange'); GLOW.inputs[1].default_value = .48; GLOW.inputs[2].default_value = .70; N.links.new(no.outputs[0], GLOW.inputs[0]); N.links.new(GLOW.outputs[0], pb.inputs['Emission Strength']); pb.inputs['Emission Color'].default_value = (1, .20, .03, 1)
bpy.ops.mesh.primitive_cylinder_add(radius=.265, depth=.10, vertices=48, location=(-.5, 2.3, .74)); bpy.context.object.data.materials.append(em)
la = bpy.data.lights.new('fire', 'POINT'); la.color = (1, .42, .12); la.shadow_soft_size = .16; LAMP = bpy.data.objects.new('fire', la); s.collection.objects.link(LAMP); LAMP.location = (-.5, 2.35, 1.12)
HEAT = {}
for f_ in sorted(os.listdir(O + 'fire')) if os.path.isdir(O + 'fire') else []: HEAT[int(f_[:4])] = float((np.load(O + 'fire/' + f_)['heat'].astype('f4') ** 2).sum()) * 8e-6 * 1000
PROPS = [put(l.split()[0], *[float(x) for x in (l.split()[1], l.split()[2], l.split()[4], l.split()[3])]) for l in open(WK + '/props.txt')]; REST = [[o.matrix_world.copy() for o in p] for p in PROPS]; LI = np.loadtxt(O + 'light.txt', ndmin=2)

# ---- The two.
TWO = []
for k in ('woman', 'man'):
    f = R.Fig(who(k)); z = np.load(O + ('hero' if k == 'woman' else 'foe') + '.npz'); TWO.append((f, z['D'], z['X']))
    if k == 'man':
        for o in f.o:
            for m in o.data.materials: frosted(m, .30, False, .7)


# ---- Ice.
def icemat(milky=0.):
    m = bpy.data.materials.new('ice'); m.use_nodes = True; N = m.node_tree; L = N.links.new; out = next(x for x in N.nodes if x.type == 'OUTPUT_MATERIAL'); clear = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED')
    clear.inputs['Base Color'].default_value = (.95, .985, 1, 1); clear.inputs['Transmission Weight'].default_value = 1; clear.inputs['IOR'].default_value = 1.31; clear.inputs['Roughness'].default_value = .035
    va = N.nodes.new('ShaderNodeVolumeAbsorption'); va.inputs['Color'].default_value = (.34, .70, .86, 1); va.inputs['Density'].default_value = 3.2; L(va.outputs[0], out.inputs['Volume'])
    white = N.nodes.new('ShaderNodeBsdfPrincipled'); white.inputs['Base Color'].default_value = (.80, .90, .97, 1); white.inputs['Roughness'].default_value = .42; white.inputs['Subsurface Weight'].default_value = .8; white.inputs['Subsurface Radius'].default_value = (.5, .8, 1.); white.inputs['Subsurface Scale'].default_value = .05
    co = N.nodes.new('ShaderNodeTexCoord'); n1 = N.nodes.new('ShaderNodeTexNoise'); n1.inputs['Scale'].default_value = 26; n1.inputs['Detail'].default_value = 9; n1.inputs['Roughness'].default_value = .68; L(co.outputs['Object'], n1.inputs[0]); sheets = []  # flat cracks: thin sheets where a wandering value goes through its middle, here and there
    for sc_, at_ in ((4.6, (0, 0, 0)), (7.5, (3, 8, 5))):
        mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Location'].default_value = at_; mp.inputs['Scale'].default_value = (.7, 1.2, 1); L(co.outputs['Object'], mp.inputs[0]); q = N.nodes.new('ShaderNodeTexNoise'); q.inputs['Scale'].default_value = sc_; q.inputs['Detail'].default_value = 1.; q.inputs['Roughness'].default_value = .35; q.inputs['Distortion'].default_value = .5; L(mp.outputs[0], q.inputs['Vector'])
        d_ = N.nodes.new('ShaderNodeMath'); d_.operation = 'COMPARE'; d_.inputs[1].default_value = .5; d_.inputs[2].default_value = .0045; L(q.outputs[0], d_.inputs[0]); m_ = N.nodes.new('ShaderNodeMath'); m_.operation = 'MULTIPLY'; L(d_.outputs[0], m_.inputs[0]); mr = N.nodes.new('ShaderNodeMapRange'); mr.inputs[1].default_value = .46; mr.inputs[2].default_value = .60; mr.inputs[4].default_value = .6; L(n1.outputs[0], mr.inputs[0]); L(mr.outputs[0], m_.inputs[1]); sheets.append(m_.outputs[0])
    at = N.nodes.new('ShaderNodeAttribute'); at.attribute_name = 'white'
    # white where it is struck, cloudy patches, thin cracks
    x1 = N.nodes.new('ShaderNodeMath'); x1.operation = 'MULTIPLY_ADD'; L(at.outputs['Fac'], x1.inputs[0]); x1.inputs[1].default_value = .40; L(n1.outputs[0], x1.inputs[2]); r1 = N.nodes.new('ShaderNodeMapRange'); r1.inputs[1].default_value = .68; r1.inputs[2].default_value = 1.06; r1.inputs[4].default_value = .92; L(x1.outputs[0], r1.inputs[0])
    r2 = N.nodes.new('ShaderNodeMath'); r2.operation = 'MAXIMUM'; L(sheets[0], r2.inputs[0]); L(sheets[1], r2.inputs[1]); mxx = N.nodes.new('ShaderNodeMath'); mxx.operation = 'MAXIMUM'; L(r1.outputs[0], mxx.inputs[0]); L(r2.outputs[0], mxx.inputs[1])
    # frost feathers: needles that run out from where each one began
    vo = N.nodes.new('ShaderNodeTexVoronoi'); vo.inputs['Scale'].default_value = 8.5; L(co.outputs['Object'], vo.inputs['Vector']); V = lambda op, *a_: (lambda x: ([L(k, x.inputs[i_]) if hasattr(k, 'links') else setattr(x.inputs[i_], 'default_value', k) for i_, k in enumerate(a_)], setattr(x, 'operation', op), x.outputs[0])[2])(N.nodes.new('ShaderNodeVectorMath'))
    away = V('SUBTRACT', co.outputs['Object'], vo.outputs['Position']); star = V('ADD', V('MULTIPLY', V('NORMALIZE', away), (7.5, 7.5, 7.5)), V('MULTIPLY', vo.outputs['Color'], (50, 50, 50))); n3 = N.nodes.new('ShaderNodeTexNoise'); n3.inputs['Scale'].default_value = 1.; n3.inputs['Detail'].default_value = 3; n3.inputs['Roughness'].default_value = .75; L(star, n3.inputs['Vector'])
    r3 = N.nodes.new('ShaderNodeMapRange'); r3.inputs[1].default_value = .53; r3.inputs[2].default_value = .63; L(n3.outputs[0], r3.inputs[0]); r4 = N.nodes.new('ShaderNodeMapRange'); r4.inputs[1].default_value = .15; r4.inputs[2].default_value = .62; r4.inputs[3].default_value = .85; r4.inputs[4].default_value = 0; L(vo.outputs['Distance'], r4.inputs[0]); fe = N.nodes.new('ShaderNodeMath'); fe.operation = 'MULTIPLY'; L(r3.outputs[0], fe.inputs[0]); L(r4.outputs[0], fe.inputs[1]); mx3 = N.nodes.new('ShaderNodeMath'); mx3.operation = 'MAXIMUM'; L(mxx.outputs[0], mx3.inputs[0]); L(fe.outputs[0], mx3.inputs[1]); mxx = mx3
    bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .30; bu.inputs['Distance'].default_value = .008; L(n1.outputs[0], bu.inputs['Height']); L(bu.outputs[0], clear.inputs['Normal']); L(bu.outputs[0], white.inputs['Normal'])
    mk = N.nodes.new('ShaderNodeMath'); mk.operation = 'MAXIMUM'; mk.inputs[1].default_value = milky; L(mxx.outputs[0], mk.inputs[0]); mx = N.nodes.new('ShaderNodeMixShader'); L(mk.outputs[0], mx.inputs[0]); L(clear.outputs[0], mx.inputs[1]); L(white.outputs[0], mx.inputs[2])
    # light goes through it: no black shadows, and what lies in it still gets the sky
    lp = N.nodes.new('ShaderNodeLightPath'); tr = N.nodes.new('ShaderNodeBsdfTransparent'); tr.inputs[0].default_value = (.88, .93, .96, 1); m2 = N.nodes.new('ShaderNodeMixShader'); th = N.nodes.new('ShaderNodeMath'); th.operation = 'MAXIMUM'; L(lp.outputs['Is Shadow Ray'], th.inputs[0]); L(lp.outputs['Is Diffuse Ray'], th.inputs[1]); L(th.outputs[0], m2.inputs[0]); L(mx.outputs[0], m2.inputs[1]); L(tr.outputs[0], m2.inputs[2]); L(m2.outputs[0], out.inputs[0]); return m


ICE, LUMP = icemat(), icemat(.72)  # what flew was torn loose and shaken: clouded all through


class Ice:
    def __init__(q, f):
        d = open(f, 'rb').read(); nv, nt_ = np.frombuffer(d, 'i4', 2); v = np.frombuffer(d, 'f4', nv * 12, 8).reshape(nv, 12); t = np.frombuffer(d, 'i4', nt_ * 3, 8 + nv * 48).reshape(nt_, 3); q.v = v
        me = bpy.data.meshes.new('ice'); me.vertices.add(nv); me.vertices.foreach_set('co', v[:, :3].astype('f4').ravel()); me.loops.add(nt_ * 3); me.loops.foreach_set('vertex_index', t.ravel()); me.polygons.add(nt_); me.polygons.foreach_set('loop_start', np.arange(0, nt_ * 3, 3, dtype='i4')); me.update(calc_edges=True); me.validate()
        at = me.attributes.new('white', 'FLOAT', 'POINT'); at.data.foreach_set('value', v[:, 9].astype('f4')); me.materials.append(ICE); me.polygons.foreach_set('use_smooth', [False] * nt_); q.o = bpy.data.objects.new('ice', me); s.collection.objects.link(q.o)
        # sharp where it is broken, soft where it is rounded
        me.polygons.foreach_set('use_smooth', [True] * nt_); me.set_sharp_from_angle(angle=math.radians(34)); q.last = None
    def grow(q, t):
        g = np.clip((t - q.v[:, 11] - .02) / .42, 0, 1); g = g * g * (3 - 2 * g); key = round(float(g.sum()), 2)
        if key == q.last: return
        q.last = key; q.o.data.vertices.foreach_set('co', (q.v[:, 6:9] + (q.v[:, :3] - q.v[:, 6:9]) * g[:, None]).astype('f4').ravel()); q.o.data.update(); q.o.hide_render = float(g.max()) <= 0


fs = sorted(os.listdir(O)); bodies = {f: Ice(O + f) for f in fs if f.startswith(('ice', 'crust')) and f.endswith('.bin')}; pieces = [Ice(O + f'chunk{i}.bin') for i in range(sum(f.startswith('chunk') and f.endswith('.bin') for f in fs))]
for k in pieces: k.o.rotation_mode = 'QUATERNION'
CH = np.loadtxt(O + 'chunks.txt', ndmin=2) if pieces else np.zeros((0, 9)); BI = np.loadtxt(O + 'bits.txt', ndmin=2)
# a few splinter shapes: broken, never round
SHAPES = []
for i in range(9):
    g = random.Random(i); vv = []; n = g.randint(4, 6)
    for z in (-1, -.35, .5, 1):
        k = (0.12, 1., .8, .1)[(-1, -.35, .5, 1).index(z)]
        for j in range(n): an = 6.283 * (j + g.uniform(-.3, .3)) / n; vv.append((math.cos(an) * k * g.uniform(.6, 1), math.sin(an) * k * g.uniform(.6, 1), z + g.uniform(-.12, .12)))
    ff = [(z * n + j, z * n + (j + 1) % n, (z + 1) * n + (j + 1) % n, (z + 1) * n + j) for z in range(3) for j in range(n)] + [tuple(range(n))[::-1], tuple(range(3 * n, 4 * n))]
    me = bpy.data.meshes.new('bit'); me.from_pydata(vv, [], ff); at = me.attributes.new('white', 'FLOAT', 'POINT'); at.data.foreach_set('value', [g.uniform(.45, 1.)] * len(vv)); me.materials.append(LUMP); SHAPES.append(me)
BITS = []


def stage(i):
    t = i / FPS - BLAST; i -= AHEAD; broke = t >= BREAK and len(pieces) > 0; g = min(1, max(0, (t - .08) / .5))
    for f_, D_, X_1 in TWO: k = min(len(D_) - 1, i + AHEAD); f_.set(D_[k], X_1[k])
    for o, x, y, m_, z, ph in BENT:
        far = math.hypot(x, max(0, y - 6.2) * .5); u = t - max(0, y - .5) / 36; hard = math.exp(-(far / 1.15) ** 2) * math.exp(-max(0, y - 6) / 1.2); b_ = 0 if u < 0 else (min(1, u / .05) if u < .45 else .22 + .78 * math.exp(-(u - .45) / .16) * math.cos((u - .45) * 13)); an = hard * b_ * (1.25 + .16 * math.sin(u * 61 + ph) * (u < .45)); sw = .03 * math.sin(i * .11 + ph)
        o.matrix_world = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(-an + sw, 4, 'X') @ m_ @ Matrix.Scale(z, 4)
    heat = HEAT.get(i + AHEAD, 0); la.energy = 7 * heat; la.use_shadow = True; GLOW.inputs[4].default_value = 5.5 * (1 if t < .06 else max(0, math.exp(-(t - .06) / .09) - .02))
    for k, (p, m0) in enumerate(zip(PROPS, REST)):
        c = LI[(LI[:, 0] == max(0, i)) & (LI[:, 1] == k)][0]; M = Matrix.Translation(c[2:5]) @ Quaternion((c[8], c[5], c[6], c[7])).to_matrix().to_4x4() if i >= 0 else Matrix()
        for o, m_ in zip(p, m0): o.matrix_world = M @ m_
    for v, amt in COLD: v.outputs[0].default_value = amt * g
    for n, q in bodies.items():
        q.grow(t - CAUGHT if n == 'ice0.bin' else t)  # the body is driven back first
        if n == 'ice0.bin' and broke: q.o.hide_render = True
    now = {int(c[1]): c for c in CH[CH[:, 0] == i]} if broke else {}
    for k, q in enumerate(pieces):
        q.o.hide_render = k not in now
        if k in now: c = now[k]; q.o.location = c[2:5]; q.o.rotation_quaternion = (c[8], c[5], c[6], c[7])
    b = BI[BI[:, 0] == i]; fast = np.linalg.norm(b[:, 11:14], axis=1); b = b[(fast < 5.) | (b[:, 8] > .03)]
    while len(BITS) < len(b): o = bpy.data.objects.new('b', SHAPES[len(BITS) % 9]); s.collection.objects.link(o); o.rotation_mode = 'QUATERNION'; BITS.append(o)
    for k, o in enumerate(BITS):
        o.hide_render = k >= len(b)
        if k < len(b): c = b[k]; o.location = c[1:4]; o.rotation_quaternion = Quaternion(Vector(c[4:7]), c[7]); o.scale = (c[8] * c[9], c[8] * c[9], c[8])


c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; c.data.clip_start = .02; c.data.clip_end = 600; c.location = CAM; c.rotation_euler = (Vector(TO) - Vector(CAM)).to_track_quat('-Z', 'Y').to_euler(); c.data.lens = LENS
bpy.context.view_layer.use_pass_z = True; r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'
out = os.environ.get('PLATES', WK + '/plates'); os.makedirs(out, exist_ok=True)
import time
for i in [int(x) for x in WHICH.split(',')]:
    t0 = time.time(); stage(i); r.filepath = f'{out}/{i:04d}.exr'; bpy.ops.render.render(write_still=True); print('FRAME', i, round(time.time() - t0, 1), flush=True)
