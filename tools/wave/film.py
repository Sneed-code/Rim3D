"""Plates of a crushing wave film, without the water: blender -b -P film.py -- <work> <width> <height> <samples> <part of parts, 0/2> <first> <last> <step> <eye x,y,z> <looks at x,y,z> <lens> [moves by x,y,z]
<work>: ph/ (free Poly Haven scans: brown_mud_leaves_01, weathered_planks, stone_block_wall, sky.hdr), motion.npz and motion.json (motion.py). Writes <work>/plates/NNNN.f32 (colour, metres along the ray)
and <work>/film.txt's cameras (cams.txt); look.cpp puts the water in with the game's own shader text. Places are the sim's."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair']
import bpy, OpenEXR
from mathutils import Vector, Quaternion
import rend as R
from cast import who
a = sys.argv[sys.argv.index('--') + 1:]; WK, W, H, SPP = a[0], int(a[1]), int(a[2]), int(a[3]); PART, OF = map(int, a[4].split('/')); FIRST, LAST, STEP = map(int, a[5:8]); EYE, TO = (np.array([float(x) for x in q.split(',')]) for q in a[8:10]); LENS = float(a[10]); MOVES = np.array([float(x) for x in a[11].split(',')]) if len(a) > 11 else np.zeros(3)
P = WK + '/ph/'; J = json.load(open(WK + '/motion.json')); Z = np.load(WK + '/motion.npz')
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; R.sc = s; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 3; s.cycles.diffuse_bounces = 2; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H
r.threads_mode = 'FIXED'; r.threads = int(os.environ.get('THREADS', '2')); s.view_layers[0].use_pass_z = True
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .8
SUN = Vector((-.45, -.62, .64)).normalized(); su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 3.4; su.data.angle = .01; su.data.color = (1, .94, .85); s.collection.objects.link(su); su.rotation_euler = (-SUN).to_track_quat('-Z', 'Y').to_euler()


def mat(n, size, bump, box=False, tint=1., sat=1.):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); co = N.nodes.new('ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / size,) * 3; L(co.outputs['Object'], mp.inputs[0])
    oi = N.nodes.new('ShaderNodeObjectInfo'); sc_ = N.nodes.new('ShaderNodeVectorMath'); sc_.operation = 'SCALE'; sc_.inputs[0].default_value = (7, 5, 3); L(oi.outputs['Random'], sc_.inputs['Scale'])
    if box: L(sc_.outputs[0], mp.inputs['Location'])
    def t(k, c):
        x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; L(mp.outputs[0], x.inputs[0])
        if box: x.projection = 'BOX'; x.projection_blend = .1
        return x.outputs[0]
    mu = N.nodes.new('ShaderNodeVectorMath'); mu.operation = 'SCALE'; mu.inputs['Scale'].default_value = tint; L(t('diff', 'sRGB'), mu.inputs[0]); hs = N.nodes.new('ShaderNodeHueSaturation'); hs.inputs['Saturation'].default_value = sat; L(mu.outputs[0], hs.inputs['Color']); L(hs.outputs[0], b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Distance'].default_value = bump; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


bpy.ops.mesh.primitive_plane_add(size=600); bpy.context.object.data.materials.append(mat('brown_mud_leaves_01', 2.6, .03))
WOOD, STONE = mat('weathered_planks', 1.4, .01, True, .8), mat('stone_block_wall', 2.2, .03, True, 2.2, .3)
FIG = []
for k, n in enumerate(J['who']): FIG.append((R.Fig(who(n)), Z[f'{k}_D'], Z[f'{k}_X']))


def block(name, half, m, bevel=.008):
    me = bpy.data.meshes.new(name); hx, hy, hz = half; v = [(x * hx, y * hy, z * hz) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]; me.from_pydata(v, [], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]); me.materials.append(m); o = bpy.data.objects.new(name, me); s.collection.objects.link(o)
    b = o.modifiers.new('b', 'BEVEL'); b.width = min(bevel, .3 * min(half)); b.segments = 2; return o


WALLS = []
for q in J['walls']:  # wood: upright boards on two rails; stone: blocks in courses
    rn = np.random.default_rng(q['id']); parts = []
    if q['stuff'] == 0:
        for i in range(5): h = 1.42 + rn.uniform(-.02, .02); o = block('b', (.024, .097, h), WOOD); o.location = (q['x'] + .46 + rn.uniform(-.004, .004), q['y'] + .1 + .2 * i, h); parts.append(o)
        for z in (.5, 2.4): o = block('r', (.045, .5, .06), WOOD); o.location = (q['x'] + .54, q['y'] + .5, z); parts.append(o)
        o = block('p', (.06, .06, 1.45), WOOD); o.location = (q['x'] + .6, q['y'] + .5, 1.45); parts.append(o)
    else:
        for c in range(8):
            for i in range(2): o = block('s', (.30 + rn.uniform(-.012, .012), .247, .182), STONE, .025); o.location = (q['x'] + .5, q['y'] + .25 + .5 * i, .1825 + .365 * c); parts.append(o)
    WALLS.append((q, parts))
POOL = {}


def put(key, half, m, at, q):
    o = POOL.get(key) or POOL.setdefault(key, block(str(key), half, m, .02)); o.location = at; o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = Quaternion(q); o.hide_render = False


STUFF = dict(WoodLog=WOOD, Steel=None, Cloth=None)
def plain(n, col, rough, metal, scale, bump):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); b.inputs['Metallic'].default_value = metal; no = N.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = scale; no.inputs['Detail'].default_value = 9; rp = N.nodes.new('ShaderNodeValToRGB'); rp.color_ramp.elements[0].color = (*[c * .55 for c in col], 1); rp.color_ramp.elements[1].color = (*col, 1)
    N.links.new(no.outputs[0], rp.inputs[0]); N.links.new(rp.outputs[0], b.inputs['Base Color']); b.inputs['Roughness'].default_value = rough; bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Distance'].default_value = bump; N.links.new(no.outputs[0], bu.inputs['Height']); N.links.new(bu.outputs[0], b.inputs['Normal']); return m
STUFF['BlocksGranite'] = STONE; STUFF['Steel'], STUFF['Cloth'] = plain('steel', (.42, .43, .45), .38, .9, 30, .002), plain('cloth', (.50, .43, .32), .95, 0, 60, .01)
c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; c.data.clip_start = .05; c.data.clip_end = 900; c.data.lens = LENS
r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '32'; r.image_settings.exr_codec = 'ZIP'
os.makedirs(WK + '/plates', exist_ok=True); ease = lambda t: t * t * (3 - 2 * t); cam = lambda i: (EYE + MOVES * ease(min(1, max(0, i / max(1, LAST)))), TO + MOVES * .8 * ease(min(1, max(0, i / max(1, LAST)))))
if PART == 0:
    with open(WK + '/cams.txt', 'w') as f: [f.write(' '.join('%.4f' % x for x in (*cam(i)[0], *cam(i)[1], LENS)) + '\n') for i in range(LAST + 1)]
ys, xs = np.mgrid[0:H, 0:W]
for i in range(FIRST + PART * STEP, LAST + 1, STEP * OF):
    out = f'{WK}/plates/{i:04d}'
    if os.path.exists(out + '.f32'): continue
    at, to = cam(i); c.location = at; c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
    for f, D, X in FIG: f.set(D[i], X[i])
    for q, parts in WALLS:
        for o in parts: o.hide_render = i >= q['gone']
    for o in POOL.values(): o.hide_render = True
    for q in J['item'][i]: put(q[0], q[9:12], STUFF[q[1]], q[2:5], q[5:9])
    for n, q in enumerate(J['bit'][i]): put(('bit', n, q[0], round(q[9], 3), round(q[11], 3)), q[9:12], STONE if q[0] == 2 else WOOD, q[2:5], q[5:9])
    r.filepath = out + '.exr'; bpy.ops.render.render(write_still=True)
    ch = OpenEXR.File(out + '.exr').parts; al = {k: v for p in ch for k, v in p.channels.items()}; rgb = next((v.pixels for k, v in al.items() if 'Combined' in k), None)
    if rgb is None or rgb.ndim < 3: rgb = np.stack([next(v.pixels for k, v in al.items() if k.endswith('Combined.' + x)) for x in 'RGB'], 2)
    z = next(v.pixels for k, v in al.items() if 'Depth' in k); z = z[..., 0] if z.ndim == 3 else z; t = 18 / LENS; z = z * np.sqrt(1 + (((xs + .5) / W * 2 - 1) * t) ** 2 + ((1 - (ys + .5) / H * 2) * t * H / W) ** 2)
    np.dstack([rgb[..., :3], np.minimum(z, 5000)]).astype('f4').tofile(out + '.f32'); os.remove(out + '.exr'); print('FRAME', i, flush=True)
