"""Plates with depth for a rough spell film: blender -b -P film.py -- <work> <spell> <width> <height> <samples> <frames|all>
<work> holds ph/ (free scans from Poly Haven: ground, sky, crate) and o/ (motion.py, ice). comp.py lays the live effects over them."""
import sys, os, math, json, time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair']
import bpy
from mathutils import Vector, Matrix, Quaternion
import rend as R
from cast import who
WK, SPELL, W, H, SPP, WHICH = (a := sys.argv[sys.argv.index('--') + 1:])[0], a[1], int(a[2]), int(a[3]), int(a[4]), a[5]; O, P = WK + '/o/', WK + '/ph/'; J = json.load(open(O + SPELL + '.json')); Z = np.load(O + SPELL + '.npz')
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; R.sc = s; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = 'RAW' not in os.environ; s.cycles.max_bounces = 5; s.cycles.diffuse_bounces = 2; s.cycles.glossy_bounces = 2; s.cycles.transmission_bounces = 5; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H
if 'THREADS' in os.environ: r.threads_mode = 'FIXED'; r.threads = int(os.environ['THREADS'])
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); tc = nt.nodes.new('ShaderNodeTexCoord'); mp = nt.nodes.new('ShaderNodeMapping'); mp.inputs['Rotation'].default_value = (0, 0, math.radians(100)); nt.links.new(tc.outputs['Generated'], mp.inputs[0]); nt.links.new(mp.outputs[0], e.inputs[0]); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = J.get('sky', 1.)


def mat(n, sc, bump=.6):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); g = N.nodes.new('ShaderNodeNewGeometry'); m_ = N.nodes.new('ShaderNodeMapping'); m_.inputs['Scale'].default_value = (sc,) * 3; L(g.outputs['Position'], m_.inputs[0])
    def t(k, c): x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg'); x.image.colorspace_settings.name = c; x.projection = 'BOX'; x.projection_blend = .15; L(m_.outputs[0], x.inputs[0]); return x.outputs[0]
    L(t('diff', 'sRGB'), b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = bump; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


bpy.ops.mesh.primitive_plane_add(size=300); bpy.context.object.data.materials.append(mat('brown_mud_leaves_01', .4))
if J['stairs']:
    cm = mat('concrete_floor_worn_001', .5, .3)
    def block(y0, y1, z):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(0, (y0 + y1) / 2, z / 2)); o = bpy.context.object; o.scale = (3.2, y1 - y0, z); bpy.ops.object.transform_apply(location=True, scale=True); o.data.materials.append(cm); q = o.modifiers.new('b', 'BEVEL'); q.width = .015; q.segments = 2
    for k in range(12): block(6 + .3 * k, 6.3 + .3 * k - .001, .17 * (k + 1))
    block(9.6, 22, 2.04)
FIG = [(R.Fig(who(k[:-2])), Z[k], Z[k[:-2] + '_X']) for k in Z.files if k.endswith('_D')]; MARKS = J.get('marks', {})
for k, f in zip([k[:-2] for k in Z.files if k.endswith('_D')], FIG):
    for o in f[0].o: o.pass_index = MARKS.get(k, 0)


def load(n):
    b4 = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f'{P}{n}/{n}.gltf'); bpy.context.view_layer.update(); return [o for o in bpy.data.objects if o not in b4 and o.type == 'MESH']


THINGS = []
for t in J['things']:
    new = load(t['model']); q = [o.matrix_world @ Vector(c) for o in new for c in o.bound_box]; lo = [min(p[k] for p in q) for k in range(3)]; hi = [max(p[k] for p in q) for k in range(3)]; S = Matrix.Diagonal((*[t['size'][k] / (hi[k] - lo[k]) for k in range(3)], 1)) @ Matrix.Translation([-(lo[k] + hi[k]) / 2 for k in range(3)])
    THINGS.append((t, [(o, S @ o.matrix_world) for o in new]))
    for o in new: o.pass_index = MARKS.get('thing', 0)


def icemat():
    m = bpy.data.materials.new('ice'); m.use_nodes = True; N = m.node_tree; L = N.links.new; out = next(x for x in N.nodes if x.type == 'OUTPUT_MATERIAL'); c = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); c.inputs['Base Color'].default_value = (.93, .98, 1, 1); c.inputs['Transmission Weight'].default_value = 1; c.inputs['IOR'].default_value = 1.31; c.inputs['Roughness'].default_value = .05
    va = N.nodes.new('ShaderNodeVolumeAbsorption'); va.inputs['Color'].default_value = (.34, .70, .86, 1); va.inputs['Density'].default_value = 3.2; L(va.outputs[0], out.inputs['Volume']); wh = N.nodes.new('ShaderNodeBsdfPrincipled'); wh.inputs['Base Color'].default_value = (.80, .90, .97, 1); wh.inputs['Roughness'].default_value = .45
    at = N.nodes.new('ShaderNodeAttribute'); at.attribute_name = 'white'; co = N.nodes.new('ShaderNodeTexCoord'); no = N.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 26; no.inputs['Detail'].default_value = 9; no.inputs['Roughness'].default_value = .68; L(co.outputs['Object'], no.inputs[0]); x1 = N.nodes.new('ShaderNodeMath'); x1.operation = 'MULTIPLY_ADD'; x1.inputs[1].default_value = .4; L(at.outputs['Fac'], x1.inputs[0]); L(no.outputs[0], x1.inputs[2]); r1 = N.nodes.new('ShaderNodeMapRange'); r1.inputs[1].default_value = .66; r1.inputs[2].default_value = 1.; r1.inputs[4].default_value = .92; L(x1.outputs[0], r1.inputs[0])
    bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .3; bu.inputs['Distance'].default_value = .008; L(no.outputs[0], bu.inputs['Height']); L(bu.outputs[0], c.inputs['Normal']); L(bu.outputs[0], wh.inputs['Normal']); mx = N.nodes.new('ShaderNodeMixShader'); L(r1.outputs[0], mx.inputs[0]); L(c.outputs[0], mx.inputs[1]); L(wh.outputs[0], mx.inputs[2])
    lp = N.nodes.new('ShaderNodeLightPath'); tr = N.nodes.new('ShaderNodeBsdfTransparent'); tr.inputs[0].default_value = (.88, .93, .96, 1); m2 = N.nodes.new('ShaderNodeMixShader'); th = N.nodes.new('ShaderNodeMath'); th.operation = 'MAXIMUM'; L(lp.outputs['Is Shadow Ray'], th.inputs[0]); L(lp.outputs['Is Diffuse Ray'], th.inputs[1]); L(th.outputs[0], m2.inputs[0]); L(mx.outputs[0], m2.inputs[1]); L(tr.outputs[0], m2.inputs[2]); L(m2.outputs[0], out.inputs[0]); return m


class Ice:
    def __init__(q, f, soft):
        d = open(f, 'rb').read(); nv, nt_ = np.frombuffer(d, 'i4', 2); q.v = np.frombuffer(d, 'f4', nv * 12, 8).reshape(nv, 12); t = np.frombuffer(d, 'i4', nt_ * 3, 8 + nv * 48); me = bpy.data.meshes.new('ice'); me.vertices.add(nv); me.vertices.foreach_set('co', q.v[:, :3].ravel()); me.loops.add(nt_ * 3); me.loops.foreach_set('vertex_index', t); me.polygons.add(nt_); me.polygons.foreach_set('loop_start', np.arange(0, nt_ * 3, 3, dtype='i4')); me.update(calc_edges=True); me.validate()
        me.attributes.new('white', 'FLOAT', 'POINT').data.foreach_set('value', q.v[:, 9]); me.materials.append(IM); me.polygons.foreach_set('use_smooth', [soft] * nt_)
        if soft: me.set_sharp_from_angle(angle=math.radians(34))
        q.o = bpy.data.objects.new('ice', me); s.collection.objects.link(q.o); q.o.rotation_mode = 'QUATERNION'; q.last = None
    def grow(q, t, melt=0.):
        g = np.clip((t - q.v[:, 11] - .02) / .42, 0, 1) * (1 - melt * melt); g = g * g * (3 - 2 * g); k = round(float(g.sum()), 2); q.o.hide_render = float(g.max()) <= 0
        if k != q.last: q.last = k; q.o.data.vertices.foreach_set('co', (q.v[:, 6:9] + (q.v[:, :3] - q.v[:, 6:9]) * g[:, None]).astype('f4').ravel()); q.o.data.update()


if J['shard']: IM = icemat(); SH, ON = Ice(O + 'shard.bin', False), Ice(O + 'ice.bin', True)
FEET = []
if J.get('ice'): IM = icemat(); FEET = [(Ice(f'{O}ice_{k}.bin', True), hit) for k, hit in J['ice']]
RING = (Ice(O + 'ring.bin', False), J['rime'][0]) if J.get('ring') else None
BITS = []
if J.get('bits'):
    # Grit and dead leaves, cut from the ground's own picture.
    gm = mat('brown_mud_leaves_01', 9., .5)
    for k in range(34):
        q = []
        for leaf in (0, 1):
            rn = np.random.default_rng(k * 2 + leaf); me = bpy.data.meshes.new('bit')
            if leaf:
                n = 7; v = [(x, y * .34 * math.sin(math.pi * (x + .5)) ** .7, .10 * math.sin(3 * x + k) + .16 * abs(y) + .03 * rn.normal()) for x in np.linspace(-.5, .5, n) for y in (-1, 0, 1)]; me.from_pydata(v, [], [(a * 3 + b, a * 3 + b + 1, a * 3 + b + 4, a * 3 + b + 3) for a in range(n - 1) for b in (0, 1)])
            else:
                import bmesh; bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=2, radius=.5); d = rn.normal(size=(5, 3)); d /= np.linalg.norm(d, axis=1)[:, None]
                for x in bm.verts: c = np.array(x.co); c = c * [1, .8, .62]; c -= sum(max(0, c @ e - .27) * e for e in d); x.co = c
                bm.to_mesh(me); bm.free()
            me.materials.append(gm); me.polygons.foreach_set('use_smooth', [bool(leaf)] * len(me.polygons)); o = bpy.data.objects.new('bit', me); s.collection.objects.link(o); o.rotation_mode = 'AXIS_ANGLE'; q.append(o)
        BITS.append(q)
LAMPS = []
for k in range(int(J.get('lamps', 8))): la = bpy.data.lights.new('g', 'POINT'); la.shadow_soft_size = .12; o = bpy.data.objects.new('g', la); s.collection.objects.link(o); LAMPS.append(o)


def stage(i):
    for f, D, X in FIG: f.set(D[i], X[i])
    for t, q in THINGS:
        c = t['at'][i]; M = Matrix.Translation(c[:3]) @ Quaternion(c[3:]).to_matrix().to_4x4()
        for o, m in q: o.matrix_world = M @ m
    if J['shard']:
        c = J['shard'][i]; SH.o.hide_render = c[6] <= 0
        if c[6] > 0: SH.o.location = c[:3]; SH.o.scale = (c[6],) * 3; SH.o.rotation_quaternion = Vector(c[3:6]).to_track_quat('X', 'Z') @ Quaternion((1, 0, 0), math.radians(c[7]))
        ON.grow(i / J['fps'] - J['hit'] - .04)
    for q, hit in FEET: q.grow(i / J['fps'] - hit)
    if RING: q, t0 = RING; t = i / J['fps'] - t0; q.grow(2.6 * t, min(1., max(0., (t - 1.9) / 1.6)))
    for k, q in enumerate(BITS):
        b = J['bits'][i][k] if k < len(J['bits'][i]) else None
        for leaf, o in enumerate(q):
            o.hide_render = b is None or (int(b[8]) % 3 == 0) != bool(leaf)
            if not o.hide_render: o.location = b[:3]; o.rotation_axis_angle = (b[6] + int(b[8]), *b[3:6]); o.scale = (max(b[7], 1e-4),) * 3
    for k, o in enumerate(LAMPS):
        g = J['glints'][i]; o.data.energy = 0 if k >= len(g) else 12.6 * g[k][6] * 2.2
        if k < len(g): o.location = g[k][:3]; o.data.color = g[k][3:6]
    at, to, le = J['cam'][i]; c = s.camera; c.location = at; c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler(); c.data.lens = le


s.camera = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(s.camera); s.camera.data.clip_start = .02; s.camera.data.clip_end = 600
bpy.context.view_layer.use_pass_z = True; bpy.context.view_layer.use_pass_object_index = bool(MARKS); r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; out = f'{WK}/plates/{SPELL}'; os.makedirs(out, exist_ok=True)
for i in range(J['frames']) if WHICH == 'all' else [int(x) for x in WHICH.split(',')]:
    if WHICH == 'all' and os.path.exists(f'{out}/{i:04d}.exr'): continue
    t0 = time.time(); stage(i); r.filepath = f'{out}/{i:04d}.exr'; bpy.ops.render.render(write_still=True); print('FRAME', i, round(time.time() - t0, 1), flush=True)
