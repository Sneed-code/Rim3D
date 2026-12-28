"""Draws film_sim's singularity: blender -b -P film.py -- <work> <sim out> <width> <height> <samples> <first,last,every> cam to lens
<work>/ph holds free Poly Haven scans (weathered_brown_planks, old_planks_02, stone_brick_wall_001, brown_mud_leaves_01, metal_plate, denim_fabric, sky.hdr),
<work>/bend.so is bend.cpp: every board and stone stands where the game would put it. Frames are the sim's, 30 a second.
Writes <work>/plates/NNNN.exr with depth; comp.py lays the hole over them. GROUND: the ground's height (film_sim prints it)."""
import sys, os, math, random, ctypes
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix, Quaternion
a = sys.argv[sys.argv.index('--') + 1:]; WK, SIM = a[0], a[1]; W, H, SPP = map(int, a[2:5]); FIRST, LAST, EVERY = map(int, a[5].split(',')); CAM = [float(x) for x in a[6].split(',')]; TO = [float(x) for x in a[7].split(',')]; LENS = float(a[8]); P = WK + '/ph/'; G = float(os.environ.get('GROUND', '0'))
B = ctypes.CDLL(WK + '/bend.so'); F5 = ctypes.c_float * 5; F7 = ctypes.c_float * 7; B.lean.argtypes = [F5, ctypes.c_float, ctypes.c_float, F7, F5]; B.recoil.restype = ctypes.c_float; B.recoil.argtypes = [ctypes.c_float]
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 4; s.cycles.diffuse_bounces = 2; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H; r.use_motion_blur = False
if 'THREADS' in os.environ: r.threads_mode = 'FIXED'; r.threads = int(os.environ['THREADS'])
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .55
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 1.5; su.data.angle = .02; su.data.color = (1, .92, .82); s.collection.objects.link(su); su.rotation_euler = Vector((.55, .45, -.62)).to_track_quat('-Z', 'Y').to_euler()


def mat(n, size, value=1., sat=1., own=True, metal=0.):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); co = N.nodes.new('ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / size,) * 3; L(co.outputs['Object'], mp.inputs[0]); oi = N.nodes.new('ShaderNodeObjectInfo')
    if own: mu = N.nodes.new('ShaderNodeVectorMath'); mu.operation = 'SCALE'; mu.inputs[0].default_value = (7.3, 3.7, 5.1); L(oi.outputs['Random'], mu.inputs['Scale']); L(mu.outputs[0], mp.inputs['Location'])
    def t(k, c):
        x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; x.projection = 'BOX'; x.projection_blend = .1; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    hs = N.nodes.new('ShaderNodeHueSaturation'); L(t('diff', 'sRGB'), hs.inputs['Color']); rm = N.nodes.new('ShaderNodeMapRange'); rm.inputs[3].default_value = .75 * value; rm.inputs[4].default_value = 1.2 * value; L(oi.outputs['Random'], rm.inputs[0]); L(rm.outputs[0], hs.inputs['Value']); hs.inputs['Saturation'].default_value = sat; b.inputs['Metallic'].default_value = metal
    L(hs.outputs[0], b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .8; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


WOOD = mat('weathered_brown_planks', 1.6, 1.5, .9); BEAM = mat('old_planks_02', 1.8, .8, .75); STONE = mat('stone_brick_wall_001', 5., .95, .8); GROUND = mat('brown_mud_leaves_01', 3., 1., 1., own=False); STEEL = mat('metal_plate', 1.2, .9, .8, metal=.8); CLOTH = mat('denim_fabric', .6, .5, .1); GRIT = mat('brown_mud_leaves_01', .35, 1.1)
MESH = {}


def box(m, hx, hy, hz, bevel=.006):
    k = (m.name, round(hx, 3), round(hy, 3), round(hz, 3))
    if k not in MESH:
        me = bpy.data.meshes.new('b'); b = bmesh.new(); bmesh.ops.create_cube(b, size=1)
        for v in b.verts: v.co = Vector((v.co.x * 2 * hx, v.co.y * 2 * hy, v.co.z * 2 * hz))
        bmesh.ops.bevel(b, geom=list(b.edges), offset=min(bevel, .3 * min(hx, hy, hz)), segments=2, affect='EDGES'); b.to_mesh(me); b.free(); me.materials.append(m); MESH[k] = me
    return MESH[k]


def grit(k):
    if k not in MESH:
        rn = np.random.default_rng(k); me = bpy.data.meshes.new('g'); b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=2, radius=1); d = rn.normal(size=(6, 3)); d /= np.linalg.norm(d, axis=1)[:, None]
        for v in b.verts: c = np.array(v.co); c = c - sum(max(0, c @ q - .6) * q for q in d); v.co = c
        b.to_mesh(me); b.free(); me.materials.append(GRIT); MESH[k] = me
    return MESH[k]


def new(me): o = bpy.data.objects.new('o', me); s.collection.objects.link(o); return o


random.seed(3); FR, WALL, GONE, ROOF, OFF, SOFT, RSOFT, well, bits, items = 0, {}, {}, set(), {}, {}, {}, {}, {}, {}
for l in open(SIM):
    t = l.split(); k = t[0]
    if k == 'frame': FR = int(t[1])
    elif k == 'wall': WALL[t[1]] = (int(t[2]), int(t[3]), int(t[4]))
    elif k == 'gone': GONE[t[1]] = FR
    elif k == 'roof': ROOF.add((int(t[1]), int(t[2])))
    elif k == 'off': OFF[int(t[1]), int(t[2])] = FR
    elif k == 'soft': SOFT.setdefault(t[1], []).append((FR, float(t[2]), float(t[3])))
    elif k == 'roofsoft': RSOFT.setdefault((int(t[1]), int(t[2])), []).append((FR, float(t[3])))
    elif k == 'well': well[FR] = [float(x) for x in t[1:]]
    elif k == 'bit': bits.setdefault(int(t[1]), {})[FR] = [int(t[2]), int(t[3])] + [float(x) for x in t[4:]]
    elif k == 'item': items.setdefault(t[1], {})[FR] = [int(t[2]), 1.] + [1.] + [float(x) for x in t[3:]]
CELLS = {(x, y) for x, y, _ in WALL.values()}; PIECES = []  # object, whose, x, y, z, half height, foot


def put(own, m, x, y, z, hx, hy, hz, bevel=.006, wob=0.): x += random.uniform(-wob, wob); y += random.uniform(-wob, wob); o = new(box(m, hx, hy, hz, bevel)); PIECES.append((o, own, x, y, z, hz)); o.location = (x, y, z)


for i, (x, y, stuff) in WALL.items():
    cx, cy = x + .5, y + .5; ns = {d for d in ((1, 0), (-1, 0), (0, 1), (0, -1)) if (x + d[0], y + d[1]) in CELLS}; ax = [(run, neg in ns, pos in ns) for run, neg, pos in ((0, (-1, 0), (1, 0)), (1, (0, -1), (0, 1))) if neg in ns or pos in ns]
    for run, neg, pos in ax:
        at = lambda q, side=0.: (cx + q, cy + side) if run == 0 else (cx + side, cy + q)
        size = lambda along, thick: (along, thick) if run == 0 else (thick, along)
        lo, hi = -.5 if neg else -.14, .5 if pos else .14
        if stuff == 1:
            for c in range(12):
                cut = [lo] + [q for q in ((-.17, .21) if c % 2 else (-.32, .02, .35)) if lo + .08 < q < hi - .08] + [hi]
                for p, q in zip(cut, cut[1:]): put(i, STONE, *at((p + q) / 2, random.uniform(-.008, .008)), G + .125 + .25 * c, *size((q - p) / 2 - .003, .14), .122, .014)
        else:
            for j in range(5):
                q = -.4 + .2 * j
                if (q < -.13 and not neg) or (q > .13 and not pos): continue
                for side in (-.1, .1): put(i, WOOD, *at(q, side), G + 1.5, *size(.096, .022), 1.5, wob=.004)
            for z in (.18, 1.5, 2.9): put(i, BEAM, *at((lo + hi) / 2), G + z, *size((hi - lo) / 2, .06), .05)
    if stuff == 0: put(i, BEAM, cx, cy, G + 1.5, .07, .07, 1.5)
for x, y in ROOF:
    for j in range(4): put((x, y), WOOD, x + .125 + .25 * j, y + .5, G + 3.05 + random.uniform(-.006, .006), .122, .5, .018)
    put((x, y), BEAM, x + .5, y + .5, G + 2.97, .5, .05, .05)
START = min(well) if well else 10 ** 9; END = max(well) if well else 10 ** 9; W0 = next(iter(well.values())) if well else None; HERE = (ctypes.c_float * 5)(*W0[:3], *W0[6:8]) if W0 else None


def last(q, f): return next((x[1:] for x in reversed(q) if x[0] <= f), None)


def stand(f):
    strong = well[f][3] if f in well else B.recoil((f - END) / 30) if f > END else 0.; sec = (f - START) / 30; out = F5()
    for o, own, x, y, z, hz in PIECES:
        roof = isinstance(own, tuple); o.hide_render = f >= (OFF if roof else GONE).get(own, 10 ** 9)
        if o.hide_render: continue
        q = last((RSOFT if roof else SOFT).get(own, []), f)
        if not strong or not q: o.matrix_world = Matrix.Translation((x, y, z)); continue
        B.lean(HERE, strong, sec, F7(q[0], (.42 if own[0] < 58 else .23) if roof else q[1], x, y, z - hz, z + hz, G), out)
        o.matrix_world = Matrix.Translation((x + out[0], y + out[1], z + out[2])) if roof else Matrix.Translation((x + out[0], y + out[1], z + out[2])) @ Vector((0, 0, 1)).rotation_difference(Vector((out[3], out[4], 1))).to_matrix().to_4x4()


OBJ = {}


def fly(kind, ids, f):
    for i, path in ids.items():
        o = OBJ.get((kind, i))
        if f not in path:
            if o: o.hide_render = True
            continue
        v = path[f]
        if not o:
            hx, hy, hz = v[10:13]; k = v[0]
            if kind == 'bit' and k == 4: me = grit(v[1] % 24)
            elif kind == 'bit': me = box({0: WOOD, 1: BEAM, 2: STONE, 3: BEAM}[k], hx, hy, hz, .004 if k < 2 else .02)
            else: me = box({0: BEAM, 1: BEAM, 2: WOOD, 3: STONE}[k], *[max(.05, q) for q in (hx, hy, hz)], .02)
            o = OBJ[kind, i] = new(me); o.rotation_mode = 'QUATERNION'
        o.hide_render = False
        for key, g in ((0, max(f - 1, min(path))), (2, min(f + 1, max(path)))):  # half a frame's way is blurred
            u = path.get(g, v); q = Quaternion(u[6:10]); q = -q if q.dot(Quaternion(v[6:10])) < 0 else q; o.location = u[3:6]; o.rotation_quaternion = q; o.keyframe_insert('location', frame=key); o.keyframe_insert('rotation_quaternion', frame=key)
        left = max(.02, min(1., 1.6 * v[2])); o.scale = (left,) * 3 if v[0] != 4 or kind != 'bit' else tuple(left * q for q in v[10:13])


bpy.ops.mesh.primitive_plane_add(size=400, location=(60, 60, G)); bpy.context.object.data.materials.append(GROUND)
if 'LINES' in os.environ:  # paving and a long fence with tall posts, so that it shows how the picture bends
    PAVE = mat('stone_brick_wall_001', 5., 1.1, .6, own=False)
    me = bpy.data.meshes.new('pave'); me.from_pydata([(30, 40, 0), (90, 40, 0), (90, 73, 0), (30, 73, 0)], [], [(0, 1, 2, 3)]); me.materials.append(PAVE); new(me).location = (0, 0, G + .004)
    for k in range(200): new(box(WOOD, .096, .022, 1.7)).location = (40 + .2 * k, 73, G + 1.7)
    for k in range(17): new(box(BEAM, .12, .12, 3.4)).location = (40 + 2.5 * k, 72.8, G + 3.4)
    for z in (.5, 1.7, 3.2, 6.6): new(box(BEAM, 20., .05, .09)).location = (60, 72.7, G + z)
c = new(bpy.data.cameras.new('c')); s.camera = c; c.location = CAM; c.rotation_euler = (Vector(TO) - Vector(CAM)).to_track_quat('-Z', 'Y').to_euler(); c.data.lens = LENS; c.data.clip_end = 2000
v = s.view_layers[0]; v.use_pass_z = True; r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '16'; r.image_settings.exr_codec = 'ZIP'; os.makedirs(WK + '/plates', exist_ok=True)
for f in ([int(q) for q in os.environ["FRAMES"].split(",")] if "FRAMES" in os.environ else range(FIRST, LAST + 1, EVERY)):
    stand(f); fly('bit', bits, f); fly('item', items, f)
    s.frame_set(1); r.filepath = f'{WK}/plates/{f:04d}.exr'; bpy.ops.render.render(write_still=True); print('FRAME', f, flush=True)
