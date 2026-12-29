"""Draws film_sim's meteor: blender -b -P film.py -- <work> <sim out> <width> <height> <samples> <first,last,every> cam to lens
<work>/ph holds free Poly Haven scans (weathered_brown_planks, old_planks_02, stone_brick_wall_001, brown_mud_leaves_01, brown_mud_02, aerial_rocks_02, sky.hdr).
Frames are the sim's, 30 a second. Writes <work>/plates/NNNN.exr with depth; comp.py lays trail, fire and earth over them."""
import sys, os, math, random
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix, Quaternion
a = sys.argv[sys.argv.index('--') + 1:]; WK, SIM = a[0], a[1]; W, H, SPP = map(int, a[2:5]); FIRST, LAST, EVERY = map(int, a[5].split(',')); CAM = [float(x) for x in a[6].split(',')]; ROCKWARDS = a[7] == 'rock'; TO = [0, 0, 1] if ROCKWARDS else [float(x) for x in a[7].split(',')]; LENS = float(a[8]); P = WK + '/ph/'
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 3; s.cycles.diffuse_bounces = 1; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H; r.use_motion_blur = False
if 'THREADS' in os.environ: r.threads_mode = 'FIXED'; r.threads = int(os.environ['THREADS'])
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .55
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 1.5; su.data.angle = .02; su.data.color = (1, .92, .82); s.collection.objects.link(su); su.rotation_euler = Vector((-.55, .45, -.62)).to_track_quat('-Z', 'Y').to_euler()


def mat(n, size, value=1., sat=1., own=True, name=None):
    m = bpy.data.materials.new(name or n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); co = N.nodes.new('ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / size,) * 3; L(co.outputs['Object'], mp.inputs[0]); oi = N.nodes.new('ShaderNodeObjectInfo')
    if own: mu = N.nodes.new('ShaderNodeVectorMath'); mu.operation = 'SCALE'; mu.inputs[0].default_value = (7.3, 3.7, 5.1); L(oi.outputs['Random'], mu.inputs['Scale']); L(mu.outputs[0], mp.inputs['Location'])
    def t(k, c):
        x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; x.projection = 'BOX'; x.projection_blend = .1; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    hs = N.nodes.new('ShaderNodeHueSaturation'); L(t('diff', 'sRGB'), hs.inputs['Color']); hs.inputs['Saturation'].default_value = sat; hs.inputs['Value'].default_value = value
    if own: rm = N.nodes.new('ShaderNodeMapRange'); rm.inputs[3].default_value = .75 * value; rm.inputs[4].default_value = 1.2 * value; L(oi.outputs['Random'], rm.inputs[0]); L(rm.outputs[0], hs.inputs['Value'])
    L(hs.outputs[0], b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .8; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


def node(m, k, **q):
    x = m.node_tree.nodes.new(k)
    for n, v in q.items(): setattr(x, n, v)
    return x


WOOD = mat('weathered_brown_planks', 1.6, 1.5, .9); BEAM = mat('old_planks_02', 1.8, .8, .75); STONE = mat('stone_brick_wall_001', 5., .95, .8); GRIT = mat('brown_mud_leaves_01', .35, 1.1, name='grit')
# The ground: soil where it is torn open, black round it, and hot in the middle for a while.
GROUND = mat('brown_mud_leaves_01', 3., 1., 1., own=False); m = GROUND; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED')
soil = mat('brown_mud_02', 2.2, .8, .9, own=False); at = node(m, 'ShaderNodeAttribute', attribute_name='burn'); sep = node(m, 'ShaderNodeSeparateColor'); L(at.outputs['Color'], sep.inputs[0]); co = node(m, 'ShaderNodeTexCoord'); mp = node(m, 'ShaderNodeMapping'); mp.inputs['Scale'].default_value = (.45,) * 3; L(co.outputs['Object'], mp.inputs[0])
im = node(m, 'ShaderNodeTexImage', image=bpy.data.images.load(P + 'brown_mud_02_diff.jpg', check_existing=True), projection='BOX'); L(mp.outputs[0], im.inputs[0]); no = node(m, 'ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 1.7; no.inputs['Detail'].default_value = 8; L(co.outputs['Object'], no.inputs[0])


def ma(op, x, y):
    q = node(GROUND, 'ShaderNodeMath', operation=op); q.use_clamp = op != 'MULTIPLY'
    for i, v in enumerate((x, y)):
        if isinstance(v, (int, float)): q.inputs[i].default_value = v
        else: L(v, q.inputs[i])
    return q.outputs[0]


was = b.inputs['Base Color'].links[0].from_socket; mi = node(m, 'ShaderNodeMix', data_type='RGBA'); L(ma('ADD', sep.outputs[0], 0.), mi.inputs[0]); L(was, mi.inputs[6]); L(im.outputs[0], mi.inputs[7]); dk = node(m, 'ShaderNodeMix', data_type='RGBA', blend_type='MULTIPLY'); L(ma('MULTIPLY', sep.outputs[1], ma('ADD', no.outputs[0], .35)), dk.inputs[0]); L(mi.outputs[2], dk.inputs[6]); dk.inputs[7].default_value = (.10, .085, .075, 1); L(dk.outputs[2], b.inputs['Base Color'])
vo = node(m, 'ShaderNodeTexVoronoi', feature='DISTANCE_TO_EDGE'); vo.inputs['Scale'].default_value = 1.6; wa = node(m, 'ShaderNodeMix', data_type='VECTOR'); wa.inputs[0].default_value = .35; L(co.outputs['Object'], wa.inputs[4]); L(no.outputs[1], wa.inputs[5]); L(wa.outputs[1], vo.inputs[0])
cr = ma('SUBTRACT', 1., ma('MULTIPLY', vo.outputs[0], 7.)); GLOW = node(m, 'ShaderNodeValue'); GLOW.outputs[0].default_value = 0.; em = ma('MULTIPLY', ma('MULTIPLY', cr, sep.outputs[2]), GLOW.outputs[0]); b.inputs['Emission Color'].default_value = (1, .22, .03, 1); L(em, b.inputs['Emission Strength'])
# The rock: black crust, white hot in its cracks and on its front.
ROCK = mat('aerial_rocks_02', 1.3, .35, .4, own=False, name='rock'); m = ROCK; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); HEAT = node(m, 'ShaderNodeValue'); HEAT.outputs[0].default_value = 1.
# As MeteorGlow has it: cracks that wander, wide ones and fine ones, and a skin that is hot in places.
co = node(m, 'ShaderNodeTexCoord'); wa = node(m, 'ShaderNodeTexNoise'); wa.inputs['Scale'].default_value = 1.9; wa.inputs['Detail'].default_value = 3; L(co.outputs['Object'], wa.inputs[0]); mx = node(m, 'ShaderNodeVectorMath', operation='MULTIPLY_ADD'); L(wa.outputs['Color'], mx.inputs[0]); mx.inputs[1].default_value = (1.5,) * 3; L(co.outputs['Object'], mx.inputs[2])
def crack(scale, wide, strong):
    n = node(ROCK, 'ShaderNodeTexNoise'); n.inputs['Scale'].default_value = scale; n.inputs['Detail'].default_value = 1.5; ROCK.node_tree.links.new(mx.outputs[0], n.inputs[0]); q = node(ROCK, 'ShaderNodeMath', operation='SUBTRACT'); ROCK.node_tree.links.new(n.outputs[0], q.inputs[0]); q.inputs[1].default_value = .5; q2 = node(ROCK, 'ShaderNodeMath', operation='ABSOLUTE'); ROCK.node_tree.links.new(q.outputs[0], q2.inputs[0]); g = node(ROCK, 'ShaderNodeMapRange'); g.inputs[1].default_value = wide; g.inputs[2].default_value = 0.; g.inputs[3].default_value = 0.; g.inputs[4].default_value = strong; ROCK.node_tree.links.new(q2.outputs[0], g.inputs[0]); return g.outputs[0]
ad = node(m, 'ShaderNodeMath', operation='ADD'); L(crack(1.5, .016, 6.), ad.inputs[0]); L(crack(3.9, .011, 3.), ad.inputs[1]); ho = node(m, 'ShaderNodeMath', operation='MULTIPLY'); L(ad.outputs[0], ho.inputs[0]); L(HEAT.outputs[0], ho.inputs[1]); sk = node(m, 'ShaderNodeMath', operation='MULTIPLY_ADD', use_clamp=False); su2 = node(m, 'ShaderNodeMapRange'); su2.inputs[1].default_value = .55; su2.inputs[2].default_value = 2.2; su2.inputs[4].default_value = 9.; L(HEAT.outputs[0], su2.inputs[0]); L(su2.outputs[0], sk.inputs[0]); L(wa.outputs[0], sk.inputs[1]); L(ho.outputs[0], sk.inputs[2]); L(sk.outputs[0], b.inputs['Emission Strength']); b.inputs['Emission Color'].default_value = (1, .26, .04, 1)
MESH = {}


def box(m, hx, hy, hz, bevel=.006):
    k = (m.name, round(hx, 2), round(hy, 2), round(hz, 2))
    if k not in MESH:
        me = bpy.data.meshes.new('b'); b = bmesh.new(); bmesh.ops.create_cube(b, size=1)
        for v in b.verts: v.co = Vector((v.co.x * 2 * hx, v.co.y * 2 * hy, v.co.z * 2 * hz))
        bmesh.ops.bevel(b, geom=list(b.edges), offset=min(bevel, .3 * min(hx, hy, hz)), segments=1, affect='EDGES'); b.to_mesh(me); b.free(); me.materials.append(m); MESH[k] = me
    return MESH[k]


def stone(k, m, cuts=14, sub=4, flat=.72):
    if (k, m.name) not in MESH:
        rn = np.random.default_rng(k); me = bpy.data.meshes.new('g'); b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=sub, radius=1); d = rn.normal(size=(cuts, 3)); d /= np.linalg.norm(d, axis=1)[:, None]; f = rn.uniform(flat, .97, cuts); wv = rn.normal(size=(9, 3)) * 4; ph = rn.uniform(0, 6, 9)
        for v in b.verts:
            c = np.array(v.co); c = c - sum(max(0, c @ q - g) * q for q, g in zip(d, f)); v.co = c * (1 + .022 * np.sin(wv @ c + ph).sum() / 2)
        b.to_mesh(me); b.free(); me.materials.append(m); MESH[k, m.name] = me
    return MESH[k, m.name]


def new(me): o = bpy.data.objects.new('o', me); s.collection.objects.link(o); return o


random.seed(3); FR, WALL, GONE, ROOF, FLOOR, OFF, HOLE, rock, lumps, bits, LAND = -1, {}, {}, [], [], {}, {}, {}, {}, {}, []
F = open(SIM)
for l in F:
    t = l.split(); k = t[0]
    if k == 'frame': FR = int(t[1])
    elif k == 'wall': WALL[t[1]] = tuple(int(x) for x in t[2:6])
    elif k == 'gone': GONE[t[1]] = FR
    elif k == 'roof': ROOF.append(tuple(int(x) for x in t[1:4]))
    elif k == 'floor': FLOOR.append(tuple(int(x) for x in t[1:4]))
    elif k == 'off': OFF[tuple(int(x) for x in t[1:4])] = FR
    elif k == 'hole': HOLE[tuple(int(x) for x in t[1:4])] = FR
    elif k == 'rock': rock[FR] = [float(x) for x in t[1:]]
    elif k == 'lump': lumps.setdefault(int(t[1]), {})[FR] = [float(x) for x in t[2:]]
    elif k == 'bit': bits.setdefault(int(t[1]), {})[FR] = [int(t[2]), int(t[3])] + [float(x) for x in t[4:]]
    elif k == 'land': LAND.append((FR, float(t[1]), float(t[2]), float(t[3]), np.array([[float(x) for x in F.readline().split()] for _ in range(int(t[4]))])))
STRUCK = next((f for f in rock if rock[f][10] >= 0), 10 ** 9); HIT = rock[STRUCK][:3] if STRUCK in rock else (0, 0, 0); Z0 = LAND[0][4]; X0, Y0, ST = LAND[0][1:4]
def G(x, y): return float(Z0[min(160, max(0, round((y - Y0) / ST))), min(160, max(0, round((x - X0) / ST)))])


# ground.cpp's folder: the broken ground as the game has it, and what it looks like some seconds after the strike.
NEW = os.environ.get('GROUND')
def skin():
    raw = open(NEW + '/skin.bin', 'rb').read(); cn, tn = np.frombuffer(raw, 'i4', 2); v = np.frombuffer(raw, 'f4', cn * 6, 8).reshape(-1, 6); f = np.frombuffer(raw, 'i4', tn * 3, 8 + cn * 24).reshape(-1, 3); me = bpy.data.meshes.new('skin'); me.from_pydata(v[:, :3].tolist(), [], f.tolist()); me.polygons.foreach_set('use_smooth', [True] * tn)
    R = float(os.environ['REACH']); uv = me.uv_layers.new(name='uv'); li = f.reshape(-1); uv.data.foreach_set('uv', ((v[li, :2] - np.array(HIT[:2]) + R) / (2 * R)).reshape(-1).astype('f4'))
    m = mat('brown_mud_02', 1.1, own=False, name='skin'); N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); im = [node(m, 'ShaderNodeTexImage', extension='EXTEND') for _ in range(2)]; u = node(m, 'ShaderNodeUVMap', uv_map='uv')
    for x in im: L(u.outputs[0], x.inputs[0])
    L(im[0].outputs[0], b.inputs['Base Color']); L(im[1].outputs[0], b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 3.2; bu = next(x for x in N.nodes if x.type == 'BUMP'); bu.inputs['Strength'].default_value = 1.; bu.inputs['Distance'].default_value = .02; me.materials.append(m); return new(me), im


# The ground, finer than the game's metre but its own heights, and far out as high as its rim.
def lay(z, broken):
    n = z.shape[0]; far = np.array([3, 8, 20, 50, 120, 300, 700]); xs = np.concatenate([X0 - far[::-1], X0 + ST * np.arange(n), X0 + ST * (n - 1) + far]); ys = np.concatenate([Y0 - far[::-1], Y0 + ST * np.arange(n), Y0 + ST * (n - 1) + far]); zz = np.pad(z, 7, 'edge').copy(); q = np.concatenate([np.linspace(1, 0, 7) ** .5, np.zeros(n), np.linspace(0, 1, 7) ** .5]); sh = np.maximum(q[None], q[:, None]); zz = zz * (1 - sh) + float(z.mean()) * sh
    XX, YY = np.meshgrid(xs, ys); d = np.hypot(XX - HIT[0], YY - HIT[1]); rn = np.random.default_rng(5); an = np.arctan2(YY - HIT[1], XX - HIT[0]); ray = sum(np.sin(k * an + rn.uniform(0, 6)) * .5 / k ** .5 for k in (3, 5, 8, 13, 21))
    if broken and not NEW: zz += (d < 8) * (rn.normal(size=d.shape) * .035 + .05 * np.sin(XX * 3.1 + YY) * np.sin(YY * 2.7 - XX)) * np.clip(1.5 - d / 6, 0, 1)
    m = zz.shape[0]; v = np.stack([XX, YY, zz], -1).reshape(-1, 3); i = np.arange(m * m).reshape(m, m); f = np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], -1).reshape(-1, 4); me = bpy.data.meshes.new('land'); me.from_pydata(v.tolist(), [], f.tolist()); me.materials.append(GROUND); me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); c = me.color_attributes.new('burn', 'FLOAT_COLOR', 'POINT')
    if broken and NEW: q = np.stack([np.zeros_like(d), np.clip((13.5 + 4.5 * ray - d) / 6., 0, 1) * np.clip(1.1 + .6 * np.sin(XX * 2.3 + YY * .7) * np.sin(YY * 1.9 - XX * .8) + rn.normal(size=d.shape) * .25, 0, 1.5), np.zeros_like(d), np.ones_like(d)], -1); c.data.foreach_set('color', q.reshape(-1).astype('f4'))
    elif broken: q = np.stack([np.clip((6.6 + 1.6 * ray - d) / 1.8, 0, 1), np.clip((11 + 3.5 * ray - d) / 7, 0, 1), np.clip((3.2 - d) / 2.4, 0, 1), np.ones_like(d)], -1); c.data.foreach_set('color', q.reshape(-1).astype('f4'))
    else: q = np.tile([0., 0., 0., 1.], (d.size, 1)); c.data.foreach_set('color', q.reshape(-1).astype('f4'))
    return new(me)


GROUNDS = [lay(LAND[0][4], False)] + ([lay(LAND[1][4], True)] if len(LAND) > 1 else [])
CELLS = {(x, y, l) for x, y, l, _ in WALL.values()}; PIECES = []


def put(own, m, x, y, z, hx, hy, hz, bevel=.006, wob=0.): x += random.uniform(-wob, wob); y += random.uniform(-wob, wob); o = new(box(m, hx, hy, hz, bevel)); PIECES.append((o, own)); o.location = (x, y, z)


for i, (x, y, lv, stuff) in WALL.items():
    g = G(x + .5, y + .5) + 3 * lv; cx, cy = x + .5, y + .5; ns = {d for d in ((1, 0), (-1, 0), (0, 1), (0, -1)) if (x + d[0], y + d[1], lv) in CELLS}; ax = [(run, neg in ns, pos in ns) for run, neg, pos in ((0, (-1, 0), (1, 0)), (1, (0, -1), (0, 1))) if neg in ns or pos in ns]
    for run, neg, pos in ax:
        at = lambda q, side=0.: (cx + q, cy + side) if run == 0 else (cx + side, cy + q)
        size = lambda along, thick: (along, thick) if run == 0 else (thick, along)
        lo, hi = -.5 if neg else -.14, .5 if pos else .14
        if stuff == 1:
            for c in range(12):
                cut = [lo] + [q for q in ((-.17, .21) if c % 2 else (-.32, .02, .35)) if lo + .08 < q < hi - .08] + [hi]
                for p, q in zip(cut, cut[1:]): put(i, STONE, *at((p + q) / 2, random.uniform(-.008, .008)), g + .125 + .25 * c, *size((q - p) / 2 - .003, .14), .122, .014)
        else:
            for j in range(5):
                q = -.4 + .2 * j
                if (q < -.13 and not neg) or (q > .13 and not pos): continue
                for side in (-.1, .1): put(i, WOOD, *at(q, side), g + 1.5, *size(.096, .022), 1.5, wob=.004)
            for z in (.18, 2.9): put(i, BEAM, *at((lo + hi) / 2), g + z, *size((hi - lo) / 2, .14), .07)
    if stuff == 0: put(i, BEAM, cx, cy, g + 1.5, .07, .07, 1.5)
for q, up in [(q, 3.05) for q in ROOF] + [(q, 0.) for q in FLOOR]:
    x, y, lv = q; g = G(x + .5, y + .5) + 3 * lv + up; own = ('r' if up else 'f',) + q
    for j in range(4): put(own, WOOD, x + .125 + .25 * j, y + .5, g + random.uniform(-.006, .006), .122, .5, .018)
    put(own, BEAM, x + .5, y + .5, g - .08, .5, .05, .05)


def stand(f):
    for o, own in PIECES: o.hide_render = f >= (GONE.get(own, 10 ** 9) if isinstance(own, str) else (OFF if own[0] == 'r' else HOLE).get(own[1:], 10 ** 9))


OBJ = {}


def fly(f):
    for i, path in bits.items():
        o = OBJ.get(i)
        if f not in path:
            if o: o.hide_render = True
            continue
        v = path[f]
        if not o: o = OBJ[i] = new(box({0: WOOD, 1: BEAM, 2: STONE}[v[0]], *v[9:12], .004 if v[0] < 2 else .02)); o.rotation_mode = 'QUATERNION'
        o.hide_render = False; o.location = v[2:5]; o.rotation_quaternion = v[5:9]
    for i, path in lumps.items():
        o = OBJ.get(('l', i))
        if f not in path:
            if o: o.hide_render = True
            continue
        v = path[f]
        if not o: o = OBJ['l', i] = new(stone(40 + i % 9, ROCK, 16, 4, .45)); o.rotation_mode = 'XYZ'
        o.hide_render = False; o.location = v[:3]; o.scale = (v[3],) * 3
        if not v[4]: o.rotation_euler = (f * .31 + i, f * .23, i * 2.)


# What is left of it in the hollow, as UMeteorSubsystem::LayStones has it.
STONES = []
if STRUCK in rock:
    for i in range(14):
        an, out = random.uniform(0, 6.283), 4.4 * .62 * random.random() ** .75; half = (.1 + .42 * random.random() ** 2.2) * (1.15 - .5 * out / 4.4); o = new(stone(60 + i, ROCK, 16, 4, .45)); x, y = HIT[0] + out * math.cos(an), HIT[1] + out * math.sin(an); z1 = LAND[-1][4]
        o.location = (x, y, float(z1[round((y - Y0) / ST), round((x - X0) / ST)]) + half * random.uniform(-.35, .35)); o.scale = (half,) * 3; o.rotation_euler = (random.uniform(0, 6), random.uniform(0, 6), 0); STONES.append(o)
TIMES = [float(q) for q in os.environ.get('TIMES', '').split(',') if q]  # without SHOTS: the seconds ground.cpp's pictures stand for
if NEW: SKIN, PICS = skin()


def picture(n):
    for x, kind in zip(PICS, ('soil', 'glow')): old = x.image; x.image = bpy.data.images.load(f'{NEW}/{kind}_{n:03d}.hdr'); old and bpy.data.images.remove(old)


c = new(bpy.data.cameras.new('c')); s.camera = c; c.location = CAM; c.rotation_euler = (Vector(TO) - Vector(CAM)).to_track_quat('-Z', 'Y').to_euler(); c.data.lens = LENS; c.data.clip_end = 6000
body = new(stone(7, ROCK, 18, 5)); body.rotation_mode = 'XYZ'
lamp = new(bpy.data.lights.new('g', 'POINT')); lamp.data.shadow_soft_size = 1.6; lamp.data.color = (1, .55, .25)
v = s.view_layers[0]; v.use_pass_z = True; r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '16'; r.image_settings.exr_codec = 'ZIP'; os.makedirs(WK + '/plates', exist_ok=True)
SHOTS = [q.split('/') for q in open(os.environ['SHOTS']).read().split()] if 'SHOTS' in os.environ else []  # name/frame/picture of the ground/seconds since/cam/to
for shot in SHOTS or ([int(q) for q in os.environ["FRAMES"].split(",")] if "FRAMES" in os.environ else range(FIRST, LAST + 1, EVERY)):
    f = int(shot[1]) if SHOTS else shot
    stand(f); fly(f); k = rock.get(f); t = (f - STRUCK) / 30
    for i, g in enumerate(GROUNDS): g.hide_render = (i == 1) != (t >= 0) if len(GROUNDS) > 1 else False
    body.hide_render = not k or t >= 0; lamp.data.energy = 0.
    if k and t < 0: body.location = k[:3]; body.scale = (k[7],) * 3; body.rotation_euler = (f * .4, f * .17, 0); lamp.location = [k[i] - 3 * k[3 + i] for i in range(3)]; lamp.data.energy = 90000.; HEAT.outputs[0].default_value = 2.2
    if t >= 0: lamp.location = (HIT[0], HIT[1], HIT[2] + 2 + 4 * min(1, t * 1.5)); lamp.data.energy = 70000 * min(1, (t + .02) / .06) * math.exp(-t / .5) + 1500 * math.exp(-t / 5); GLOW.outputs[0].default_value = 14 * math.exp(-t / 5); HEAT.outputs[0].default_value = math.exp(-t / 5)
    for o in STONES: o.hide_render = t < 0
    if ROCKWARDS: q = Vector(k[:3]); q -= Vector(k[3:6]) * .07 * (q - c.location).length; c.rotation_euler = (q - c.location).to_track_quat('-Z', 'Y').to_euler()  # follows it down, itself low in the picture
    if NEW and not SHOTS:
        SKIN.hide_render = t < 0
        if t >= 0: picture(min(range(len(TIMES)), key=lambda q: abs(TIMES[q] - t))); GLOW.outputs[0].default_value = 0.
    if SHOTS:
        t = float(shot[3]); GLOW.outputs[0].default_value = 0.; HEAT.outputs[0].default_value = max(0., .62 * math.exp(-t / 13.6) - .03); lamp.location = (HIT[0], HIT[1], HIT[2] + 1.); lamp.data.energy = 260 * math.exp(-t / 9)
        picture(int(shot[2])); c.location = [float(q) for q in shot[4].split(',')]; c.rotation_euler = (Vector([float(q) for q in shot[5].split(',')]) - c.location).to_track_quat('-Z', 'Y').to_euler(); f = int(shot[0])
    s.frame_set(1); r.filepath = f'{WK}/plates/{f:04d}.exr'; bpy.ops.render.render(write_still=True); print('FRAME', f, flush=True)
