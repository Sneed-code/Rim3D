"""A rough film of the entangling roots on plain ground, with the game's own shapes (RootShape.cpp) and motions (CastMotion.cpp):
  blender -b -P film.py -- <work> <shot> <width> <height> <samples> <part of parts, as 0/4> [frame,frame..]
<work>/ph: free Poly Haven scans (sky.hdr, brown_mud_leaves_01, chinese_cedar_bark). <work>/glb: animals and machines. People: tools/mocap/pair."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, HERE + '/../mocap/pair', HERE + '/../spellfx', HERE + '/../clipping']
import bpy
from mathutils import Vector, Matrix
import rend as R, rootfx as X, casting as C
from cast import who
from body import BONES
from pose import I, place, skin
from rule import Solid
a = sys.argv[sys.argv.index('--') + 1:]; WK, SHOT, W, H, SPP = a[0], a[1], int(a[2]), int(a[3]), int(a[4]); PART, OF = map(int, a[5].split('/')); FPS = int(os.environ.get('FPS', '24')); P = WK + '/ph/'
# who, where, the way they look (degrees), when the roots come
SHOTS = dict(cast=dict(seconds=3.2, caster=('woman', (-2.6, 0), 90, .35), who=[('man', (1.5, 0), -78, 1.0)], cam=((-.6, -6.4, 1.55), (-.45, 0, .85), 38)),
             close=dict(seconds=6.4, who=[('smallwoman', (0, 0), 12, .35)], cam=((-1.15, -3.0, 1.45), (0, 0, .80), 36), age=0.),
             sizes=dict(seconds=3.4, who=[('Muffalo', (2.3, 1.4), -62, .35), ('Spider', (-2.2, 1.3), 25, .55), ('Mech', (.1, 1.9), 10, .45), ('Hen', (.25, -1.9), -40, .65)], cam=((-.5, -7.6, 1.75), (.1, .6, .95), 36)))
S = SHOTS[SHOT]; N = int(S['seconds'] * FPS); LAST = 5.
R.start(W, H, SPP); s = R.sc; s.cycles.max_bounces = 4; s.render.resolution_percentage = 100
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
if 'THREADS' in os.environ: s.render.threads_mode = 'FIXED'; s.render.threads = int(os.environ['THREADS'])
nt = s.world.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .55
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 3.2; su.data.angle = .02; su.data.color = (1, .93, .84); s.collection.objects.link(su); su.rotation_euler = Vector((.62, .55, -.75)).to_track_quat('-Z', 'Y').to_euler()


def mat(n, size, uv=False, bump=.02, root=False):
    m = bpy.data.materials.new(n); m.use_nodes = True; N_ = m.node_tree; L = N_.links.new; b = next(x for x in N_.nodes if x.type == 'BSDF_PRINCIPLED'); co = N_.nodes.new('ShaderNodeTexCoord'); mp = N_.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / size,) * 3; L(co.outputs['UV' if uv else 'Object'], mp.inputs[0])
    def t(k, c): x = N_.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; x.projection = 'FLAT' if uv else 'BOX'; x.projection_blend = .15; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    col = t('diff', 'sRGB'); bu = N_.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = 1.; bu.inputs['Distance'].default_value = bump; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); L(t('rough', 'Non-Color'), b.inputs['Roughness'])
    if root:
        def mix(c1, c2, f): x = N_.nodes.new('ShaderNodeMix'); x.data_type = 'RGBA'; L(f, x.inputs[0]); (L(c1, x.inputs[6])); (L(c2, x.inputs[7]) if not isinstance(c2, tuple) else x.inputs[7].__setattr__('default_value', c2)); return x.outputs[2]
        def attr(k): x = N_.nodes.new('ShaderNodeAttribute'); x.attribute_name = k; return x.outputs['Fac']
        # Young ends: the same bark, paler and yellower. Fresh from the ground: soil in every furrow, from the ground's own picture.
        hs = N_.nodes.new('ShaderNodeHueSaturation'); hs.inputs['Value'].default_value = 2.1; hs.inputs['Saturation'].default_value = .95; hs.inputs['Hue'].default_value = .512; L(col, hs.inputs['Color']); up = N_.nodes.new('ShaderNodeHueSaturation'); up.inputs['Value'].default_value = 1.25; L(col, up.inputs['Color'])
        g = N_.nodes.new('ShaderNodeTexImage'); g.image = bpy.data.images.load(P + 'brown_mud_leaves_01_diff.jpg', check_existing=True); g.projection = 'BOX'; g.projection_blend = .2; m2 = N_.nodes.new('ShaderNodeMapping'); m2.inputs['Scale'].default_value = (1.6,) * 3; L(co.outputs['Object'], m2.inputs[0]); L(m2.outputs[0], g.inputs[0])
        no = N_.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 26; no.inputs['Detail'].default_value = 6; L(co.outputs['Object'], no.inputs[0]); q = N_.nodes.new('ShaderNodeMath'); q.operation = 'MULTIPLY_ADD'; L(attr('earth'), q.inputs[0]); q.inputs[1].default_value = 1.; L(no.outputs[0], q.inputs[2]); rr = N_.nodes.new('ShaderNodeMapRange'); rr.inputs[1].default_value = .95; rr.inputs[2].default_value = 1.25; L(q.outputs[0], rr.inputs[0])
        col = mix(mix(up.outputs[0], hs.outputs[0], attr('young')), g.outputs[0], rr.outputs[0])
    L(col, b.inputs['Base Color']); return m


GROUND, BARK, CLOD = mat('brown_mud_leaves_01', 2.6), mat('chinese_cedar_bark', .34, uv=True, bump=.006, root=True), mat('brown_mud_leaves_01', .7)
bpy.ops.mesh.primitive_plane_add(size=300); bpy.context.object.data.materials.append(GROUND)
c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; (at, to, c.data.lens) = S['cam']; c.location = at; c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler(); c.data.clip_start = .02; c.data.clip_end = 600


def lump(k):
    rn = np.random.default_rng(k); import bmesh; me = bpy.data.meshes.new('clod'); b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=3, radius=1); d = rn.normal(size=(7, 3)); d /= np.linalg.norm(d, axis=1)[:, None]; w = rn.normal(size=(9, 3)) * 4; f = rn.uniform(0, 6, 9)
    for v in b.verts: q = np.array(v.co); q = q - sum(max(0, q @ x - .55) * x for x in d); v.co = q * (1 + .10 * np.sin(w @ q + f).sum() / 3)
    b.to_mesh(me); b.free(); me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); me.materials.append(CLOD); return me


LUMPS = [lump(k) for k in range(12)]


class Soil:
    """What the roots throw up: broken ground heaped round each, clods that fly and lie."""
    def __init__(q, r, M, seed):
        rn = np.random.default_rng(seed); q.b = []; z = min(max(r.size, .35), 2.) ** .75
        for b in r.bursts:
            at = M[:3, :3] @ b[:3] + M[:3, 3]
            for k in range(46):
                heap = k < 30; an = rn.uniform(0, 6.283); rad = b[6] * (1.0 + 2.6 * rn.random() ** 1.5) if heap else b[6]; size = b[6] * (rn.uniform(.25, .75) if heap else rn.uniform(.12, .45)) * (1 if not heap else max(.35, 1.5 - .25 * rad / b[6])); o = bpy.data.objects.new('clod', LUMPS[int(rn.integers(12))]); s.collection.objects.link(o); o.rotation_mode = 'XYZ'
                q.b.append((o, heap, at + [rad * math.cos(an), rad * math.sin(an), 0], b[7] - .05 + (.05 * rad / b[6] if heap else rn.uniform(0, .10)), size, rn.uniform(0, 6.28, 3), [math.cos(an) * rn.uniform(.3, 1.5) * z, math.sin(an) * rn.uniform(.3, 1.5) * z, rn.uniform(1.2, 3.4) * z], rn.normal(size=3) * 7))
    def set(q, age):
        for o, heap, at, when, size, turn, v, spin in q.b:
            t = age - when; o.hide_render = bool(t <= 0)
            if t <= 0: continue
            if heap: u = C.ease(t / .16); o.location = (*at[:2], -size * .9 + u * size * 1.15); o.rotation_euler = turn; o.scale = (size, size * 1.15, size * .8)
            else:
                land = (v[2] + math.sqrt(v[2] ** 2 + 2 * 9.81 * .02)) / 9.81; u = min(t, land); roll = .12 * (1 - math.exp(-max(0, t - land) * 9)); o.location = (at[0] + v[0] * (u + roll), at[1] + v[1] * (u + roll), max(.3 * size, v[2] * u - 4.905 * u * u)); o.rotation_euler = np.array(turn) + np.array(spin) * (u + roll); o.scale = (size,) * 3


class RootMesh:
    def __init__(q, r):
        q.r = r; v, t = r.mesh(9.); me = q.me = bpy.data.meshes.new('roots'); n = len(t); me.vertices.add(len(v)); me.loops.add(n * 3); me.loops.foreach_set('vertex_index', t.astype('i4').ravel()); me.polygons.add(n); me.polygons.foreach_set('loop_start', np.arange(0, n * 3, 3, dtype='i4')); me.vertices.foreach_set('co', v[:, :3].ravel()); me.update(calc_edges=True); me.polygons.foreach_set('use_smooth', [True] * n)
        uv = me.uv_layers.new(); uv.data.foreach_set('uv', v[t.ravel()][:, 6:8].ravel()); [me.attributes.new(k, 'FLOAT', 'POINT').data.foreach_set('value', v[:, i]) for i, k in ((8, 'young'), (9, 'earth'))]; me.materials.append(BARK); q.o = bpy.data.objects.new('roots', me); s.collection.objects.link(q.o)
    def set(q, age, wither, strain, moves):
        q.o.hide_render = bool(age <= 0)
        if age > 0: q.me.vertices.foreach_set('co', q.r.mesh(age, wither, strain, moves)[0][:, :3].ravel()); q.me.update()


CATCH = .22  # seconds from the ground breaking to the skin they close on


class Person:
    def __init__(q, k, at, yaw, when, seed, cast=False):
        q.b = who(k); q.f = R.Fig(q.b); q.when = when; q.yaw = math.radians(yaw); q.at = at; q.cast = cast; name = 'roots' if cast else 'bound'; K = C.play(q.b, name, 'stand', fps=96, seconds=.6 - when + N / FPS + .2); q.P = []
        for i in range(N): q.P.append(place(*map(np.asarray, Solid.back(K[int(round((.6 - when + i / FPS) * 96))][1])), (*at, 0), q.yaw))
        q.r = None
        if not cast:
            D, x = place(*map(np.asarray, Solid.back(K[int(round((.6 + CATCH) * 96))][1])), (*at, 0), q.yaw); q.D0, q.x0 = D, x; V, F, B = [], [], []; k_ = 0
            for p, v in zip(q.b['parts'], skin(q.b, D, x)): V.append(v); B.append(p['W'].argmax(1)); F += [p['f'][:, :3] + k_, p['f'][:, [0, 2, 3]] + k_]; k_ += len(v)
            sk = X.sample(np.concatenate(V), np.concatenate(F), np.concatenate(B)); q.r = X.Roots(*sk, seed=seed); q.m = RootMesh(q.r); q.s = Soil(q.r, np.eye(4), seed)
    def set(q, i):
        D, x = q.P[i]; q.f.set(D, x)
        if q.r:
            t = i / FPS - q.when; T = D @ np.transpose(q.D0, (0, 2, 1)); by = x - np.einsum('nij,nj->ni', T, q.x0); q.m.set(t - .06, max(0., (t - LAST) / 1.5), 1. if .7 < t < LAST else 0., np.concatenate([np.transpose(T, (0, 2, 1)).reshape(-1, 9), by], 1)); q.s.set(t - .06)


class Beast:
    """An animal or a machine: it stands as it stood, and heaves as a whole against them."""
    def __init__(q, k, at, yaw, when, seed):
        b4 = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f'{WK}/glb/{k}.glb'); new = [o for o in bpy.data.objects if o not in b4]
        for o in [o for o in new if o.type == 'MESH' and o.name.startswith('Icosphere')]: new.remove(o); bpy.data.objects.remove(o)
        arm = next(o for o in new if o.type == 'ARMATURE'); idle = next((x for x in bpy.data.actions if 'idle' in x.name.lower()), None)
        if idle: arm.animation_data_create(); arm.animation_data.action = idle; arm.animation_data.action_slot = idle.slots[0]
        for t in (arm.animation_data.nla_tracks if arm.animation_data else []): t.mute = True
        s.frame_set(12); bpy.context.view_layer.update(); q.e = bpy.data.objects.new('e', None); s.collection.objects.link(q.e); dg = bpy.context.evaluated_depsgraph_get(); V, F, n = [], [], 0
        for o in [o for o in new if o.type == 'MESH']:
            m = bpy.data.meshes.new_from_object(o.evaluated_get(dg)); m.transform(o.matrix_world); m.calc_loop_triangles(); v = np.zeros(len(m.vertices) * 3, 'f4'); m.vertices.foreach_get('co', v); f = np.zeros(len(m.loop_triangles) * 3, 'i4'); m.loop_triangles.foreach_get('vertices', f); V.append(v.reshape(-1, 3)); F.append(f.reshape(-1, 3) + n); n += len(V[-1]); o2 = bpy.data.objects.new(k, m); s.collection.objects.link(o2); o2.parent = q.e
        for o in new: bpy.data.objects.remove(o)
        V = np.concatenate(V); lo, hi = V.min(0), V.max(0); q.mid = np.array([*(lo + hi)[:2] / 2, lo[2]]); q.M = np.array(Matrix.Translation((*at, 0)) @ Matrix.Rotation(math.radians(yaw), 4, 'Z') @ Matrix.Translation(-q.mid)); q.tall = hi[2] - lo[2]
        q.when = when; sk = X.sample(V, np.concatenate(F)); q.r = X.Roots(*sk, seed=seed); q.m = RootMesh(q.r); q.m.o.matrix_world = Matrix(q.M); q.s = Soil(q.r, q.M, seed); q.seed = seed
    def set(q, i):
        t = i / FPS - q.when; u = C.ease((t - .3) / .3) * (1 - C.ease((t - LAST) / .4)); b = t * 1.05 + q.seed * .37; h = C.ease((b % 1 - .1) / .16) * (1 - C.ease((b % 1 - .55) / .3)); w = 1 if int(b) % 2 else -1; f = 1 / (1 + q.tall); A = Matrix.Translation(q.mid) @ Matrix.Rotation(w * h * u * .035 * f + .006 * h * u * math.sin(t * 47), 4, 'X') @ Matrix.Rotation(-w * h * u * .045 * f, 4, 'Y') @ Matrix.Rotation(w * h * u * .03 * f, 4, 'Z') @ Matrix.Translation(-q.mid); q.e.matrix_world = Matrix(q.M) @ A; A = np.array(A)
        q.m.set(t - .06, max(0., (t - LAST) / 1.5), 1. if t > .7 else 0., np.concatenate([A[:3, :3].T.ravel(), A[:3, 3]])[None]); q.s.set(t - .06)


ALL = [(Person if k[0].islower() else Beast)(k, p, y, w, 7 + 5 * n) for n, (k, p, y, w) in enumerate(S['who'])]
if 'caster' in S: k, p, y, w = S['caster']; ALL.append(Person(k, p, y, w, 0, cast=True))
out = f'{WK}/fr/{SHOT}'; os.makedirs(out, exist_ok=True)
for i in [int(x) for x in a[6].split(',')] if len(a) > 6 else range(PART, N, OF):
    for q in ALL: q.set(i)
    R.shot(f'{out}/{i:04d}.jpg'); print('FRAME', i, flush=True)
