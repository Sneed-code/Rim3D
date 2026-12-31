"""Draws film_sim's storm: blender -b -P film.py -- <work> <sim out> <width> <height> <samples> <first,last,every> cam to lens
<work>/ph holds free Poly Haven scans (weathered_brown_planks, old_planks_02, stone_brick_wall_001, leafy_grass, sky.hdr). Writes <work>/plates/NNNN.exr with depth, 24 a second;
comp.py lays the storm over them."""
import sys, os, math, random
import bpy
from mathutils import Vector, Matrix, Quaternion
a = sys.argv[sys.argv.index('--') + 1:]; WK, SIM = a[0], a[1]; W, H, SPP = map(int, a[2:5]); FIRST, LAST, EVERY = map(int, a[5].split(',')); CAM = [float(x) for x in a[6].split(',')]; TO = [float(x) for x in a[7].split(',')]; LENS = float(a[8]); P = WK + '/ph/'
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 4; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H; r.fps = 24; r.use_motion_blur = True; r.motion_blur_shutter = .5
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .62
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 1.1; su.data.angle = .09; su.data.color = (1, .93, .84); s.collection.objects.link(su); su.rotation_euler = Vector((.55, -.45, -.70)).to_track_quat('-Z', 'Y').to_euler()


def mat(n, size, tint=(1, 1, 1), own=True, along=None):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); co = N.nodes.new('ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / size,) * 3; L(co.outputs['Object'], mp.inputs[0]); oi = N.nodes.new('ShaderNodeObjectInfo')
    if own:
        mu = N.nodes.new('ShaderNodeVectorMath'); mu.operation = 'SCALE'; mu.inputs[0].default_value = (7.3, 3.7, 5.1); L(oi.outputs['Random'], mu.inputs['Scale']); L(mu.outputs[0], mp.inputs['Location'])
    if along: mp.inputs['Rotation'].default_value = along
    def t(k, c):
        x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; x.projection = 'BOX'; x.projection_blend = .1; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    hs = N.nodes.new('ShaderNodeHueSaturation'); L(t('diff', 'sRGB'), hs.inputs['Color']); rm = N.nodes.new('ShaderNodeMapRange'); rm.inputs[3].default_value = .72 * tint[0]; rm.inputs[4].default_value = 1.22 * tint[0]; L(oi.outputs['Random'], rm.inputs[0]); L(rm.outputs[0], hs.inputs['Value']); hs.inputs['Saturation'].default_value = tint[1]
    L(hs.outputs[0], b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .8; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


WOOD = mat('weathered_brown_planks', 1.6, (1.5, .9)); BEAM = mat('old_planks_02', 1.8, (.8, .75)); STONE = mat('stone_brick_wall_001', 2.2, (.95, .9), own=False); STONEBIT = mat('stone_brick_wall_001', 2.2, (.95, .9)); GRASS = mat('leafy_grass', 3.0, (.80, 1.25), own=False)
MESH = {}


def box(m, hx, hy, hz, bevel=.006):
    k = (m.name, round(hx, 3), round(hy, 3), round(hz, 3))
    if k not in MESH:
        import bmesh
        me = bpy.data.meshes.new('b'); b = bmesh.new(); bmesh.ops.create_cube(b, size=1)
        for v in b.verts: v.co = Vector((v.co.x * 2 * hx, v.co.y * 2 * hy, v.co.z * 2 * hz))
        bmesh.ops.bevel(b, geom=list(b.edges), offset=min(bevel, .45 * min(hx, hy, hz)), segments=2, affect='EDGES'); b.to_mesh(me); b.free(); me.materials.append(m); MESH[k] = me
    return MESH[k]


def put(m, x, y, z, hx, hy, hz, bevel=.006, rot=None, wob=0.):
    o = bpy.data.objects.new('o', box(m, hx, hy, hz, bevel)); s.collection.objects.link(o); o.location = (x + random.uniform(-wob, wob), y + random.uniform(-wob, wob), z)
    if rot: o.rotation_euler = rot
    return o


random.seed(3); FR, WALL, GONE, ROOF, OFF, bits, items, storms = 0, {}, {}, set(), {}, {}, {}, {}
for l in open(SIM):
    t = l.split(); k = t[0]
    if k == 'frame': FR = int(t[1])
    elif k in ('wall', 'door'): WALL[t[1]] = (k, int(t[2]), int(t[3]), int(t[4]))
    elif k == 'gone': GONE[t[1]] = FR
    elif k == 'roof': ROOF.add((int(t[1]), int(t[2])))
    elif k == 'off': OFF[int(t[1]), int(t[2])] = FR
    elif k in ('bit', 'item'):
        o = 4 if k == 'bit' else 2; v = [float(x) for x in t[o:o + 10]]; (bits if k == 'bit' else items).setdefault(t[1], ([] if k == 'item' else [int(t[2])], {}))[1][FR] = v
G = float(os.environ.get('GROUND', '0')); at = lambda st: st * 24 / 30 + 1  # steps into film frames


def hide(objs, st):
    for o in objs:
        o.hide_render = False; o.keyframe_insert('hide_render', frame=1); o.hide_render = True; o.keyframe_insert('hide_render', frame=max(2, math.ceil(at(st))))
        for ly in o.animation_data.action.layers:
            for sp in ly.strips:
                for cb in sp.channelbags:
                    for fc in cb.fcurves:
                        for kp in fc.keyframe_points: kp.interpolation = 'CONSTANT'


cells = {(x, y) for _, x, y, _ in WALL.values()}
for i, (k, x, y, stuff) in WALL.items():
    cx, cy = x + .5, y + .5; n = []; ns = [(dx, dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) if (x + dx, y + dy) in cells]; alongx = any(dx for dx, _ in ns); alongy = any(dy for _, dy in ns)
    if stuff == 1 or k == 'door':
        for run, on in ((0, alongx), (1, alongy)):
            if not on: continue
            lo = -.5 if ((-1, 0) if run == 0 else (0, -1)) in ns else -.125; hi = .5 if ((1, 0) if run == 0 else (0, 1)) in ns else .125; mid, half = (lo + hi) / 2, (hi - lo) / 2; high = 1.5 if k != 'door' else .4; z = G + (1.5 if k != 'door' else 2.6); hs = (half, .125) if run == 0 else (.125, half)
            n.append(put(STONE if stuff else BEAM, cx + (mid if run == 0 else 0), cy + (mid if run else 0), z, *hs, high, .004))
        if k == 'door':
            for j in range(5): n.append(put(WOOD, cx - .4 + .2 * j, cy, G + 1.1, .096, .03, 1.1))
            for z in (.35, 1.8): n.append(put(BEAM, cx, cy + .05, G + z, .46, .02, .07))
    else:
        for run, on in ((0, alongx), (1, alongy)):
            if not on: continue
            neg = ((-1, 0) if run == 0 else (0, -1)) in ns; pos = ((1, 0) if run == 0 else (0, 1)) in ns
            for j in range(5):
                q = -.4 + .2 * j
                if (q < -.13 and not neg) or (q > .13 and not pos): continue
                for side in (-.1, .1): n.append(put(WOOD, cx + (q if run == 0 else side), cy + (side if run == 0 else q), G + 1.5 + random.uniform(-.03, .03), *((.096, .022) if run == 0 else (.022, .096)), 1.5, wob=.004))
        n.append(put(BEAM, cx, cy, G + 1.5, .07, .07, 1.5))
        for z in (.18, 1.5, 2.9):
            for run, on in ((0, alongx), (1, alongy)):
                if on: n.append(put(BEAM, cx, cy, G + z, *((.5, .06) if run == 0 else (.06, .5)), .05))
    if i in GONE: hide(n, GONE[i])
for x, y in ROOF:
    n = [put(WOOD, x + .125 + .25 * j, y + .5, G + 3.05 + random.uniform(-.006, .006), .122, .5, .018) for j in range(4)] + [put(BEAM, x + .5, y + .5, G + 2.97, .5, .05, .05)]
    if (x, y) in OFF: hide(n, OFF[x, y])


def move(o, path):
    o.rotation_mode = 'QUATERNION'; fs = sorted(path); act = bpy.data.actions.new('m'); o.animation_data_create(); o.animation_data.action = act; sl = act.slots.new('OBJECT', 'o'); o.animation_data.action_slot = sl; cb = act.layers.new('l').strips.new(type='KEYFRAME').channelbag(sl, ensure=True); last = None; Q = {}
    for f in fs:
        q = Quaternion(path[f][3:7]); q = -q if last and q.dot(last) < 0 else q; Q[f] = last = q
    for dp, n, g in (('location', 3, lambda f, i: path[f][i]), ('rotation_quaternion', 4, lambda f, i: Q[f][i])):
        for i in range(n):
            fc = cb.fcurves.new(dp, index=i); fc.keyframe_points.add(len(fs)); fc.keyframe_points.foreach_set('co', [c for f in fs for c in (at(f), g(f, i))]); fc.keyframe_points.foreach_set('interpolation', [1] * len(fs)); fc.update()
    hc = [(1, 1 if fs[0] > 0 else 0), (max(1.5, at(fs[0])), 0)] + ([(at(fs[-1]) + 1, 1)] if fs[-1] < FR else []); fc = cb.fcurves.new('hide_render'); fc.keyframe_points.add(len(hc)); fc.keyframe_points.foreach_set('co', [c for h in hc for c in h]); fc.keyframe_points.foreach_set('interpolation', [0] * len(hc)); fc.update()


for i, ((kind,), path) in bits.items():
    v = next(iter(path.values())); move(put({0: WOOD, 1: BEAM, 2: STONEBIT}[kind], 0, 0, 0, *v[7:10], .004 if kind < 2 else .02), path)
for i, (_, path) in items.items():
    v = next(iter(path.values())); move(put(BEAM, 0, 0, 0, *[max(.05, q) for q in v[7:10]], .012), path)
me = bpy.data.meshes.new('g'); N = 120; R_ = 260.; import mathutils.noise as mn
vs = [((i / N * 2 - 1) * R_ + 64, (j / N * 2 - 1) * R_ + 64, 0) for j in range(N + 1) for i in range(N + 1)]; me.from_pydata([(x, y, G + .0 * mn.noise(Vector((x * .1, y * .1, 0)))) for x, y, _ in vs], [], [(j * (N + 1) + i, j * (N + 1) + i + 1, (j + 1) * (N + 1) + i + 1, (j + 1) * (N + 1) + i) for j in range(N) for i in range(N)]); o = bpy.data.objects.new('g', me); s.collection.objects.link(o); me.materials.append(GRASS)
c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; c.location = CAM; c.rotation_euler = (Vector(TO) - Vector(CAM)).to_track_quat('-Z', 'Y').to_euler(); c.data.lens = LENS; c.data.clip_end = 2000
v = s.view_layers[0]; v.use_pass_z = True; r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '16'; r.image_settings.exr_codec = 'ZIP'; os.makedirs(WK + '/plates', exist_ok=True)
for f in range(FIRST, LAST + 1, EVERY):
    s.frame_set(f); r.filepath = f'{WK}/plates/{f:04d}.exr'; bpy.ops.render.render(write_still=True)
