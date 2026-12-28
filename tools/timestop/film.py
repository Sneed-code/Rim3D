"""Plates for a film of the time stop: blender -b -P film.py -- <work> <width> <height> <samples> <frames: all or a,b,c or first-last>
Somebody stops time with a big man almost on them and crates and earth in the air from a blast, walks round him, and time runs on. The
caster moves by the game's own CastMotion (kind Halt) and in real seconds, everything else on the world's clock, eased as UTimeStopSubsystem
eases it. <work>/ph holds free Poly Haven scans (brown_mud_leaves_01, wooden_crate_01/02, Barrel_01, sky.hdr). PAIR_WORK as for
tools/spellfx/casting.py. Writes <work>/plates/NNNN.exr (picture, depth, who is who) and <work>/film.json; comp.py lays the look over them."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair', HERE + '/../spellfx']
import bpy
import mujoco
from mathutils import Matrix, Quaternion, Vector
import casting as C
import rend as R
from cast import who
from pose import I, fk, place
from rule import Solid
a = sys.argv[sys.argv.index('--') + 1:]; WK, W, H, SPP = a[0], int(a[1]), int(a[2]), int(a[3]); P = WK + '/ph/'
FPS = 24; BEGIN, STOP, RUNS, END = .5, 1.1, 6.1, 8.2; N = int(END * FPS); T = np.arange(N) / FPS; ease = C.ease
CAM, TO, LENS = (-2.1, -5.9, 1.75), (1.55, .5, 1.02), 33.


def pace(t):
    if t < STOP: return 1.
    if t < RUNS: return max(max(0, 1 - (t - STOP) / .14) ** 2, .001)
    return .35 + .65 * ease((t - RUNS) / .22)


fine = np.arange(int(END * 960) + 2) / 960; WORLD = np.concatenate([[0], np.cumsum([pace(t) / 960 for t in fine])])[:-1]; world = lambda t: float(np.interp(t, fine, WORLD)); HOLD = world(STOP + .2)

# ---- whoever stops it, in their own seconds
WAY = np.array([(0, 0), (.42, -.75), (1.35, -1.22), (2.35, -1.12), (3.0, -.55)], float); OFF, PACE = 1.85, 1.3


def spline():
    q = np.vstack([2 * WAY[0] - WAY[1], WAY, 2 * WAY[-1] - WAY[-2]]); o = []
    for k in range(1, len(q) - 2):
        for u in np.linspace(0, 1, 60, endpoint=False): o.append(.5 * (2 * q[k] + (q[k + 1] - q[k - 1]) * u + (2 * q[k - 1] - 5 * q[k] + 4 * q[k + 1] - q[k + 2]) * u * u + (3 * q[k] - q[k - 1] - 3 * q[k + 1] + q[k + 2]) * u ** 3))
    return np.array(o + [WAY[-1]])


LINE = spline(); LONG = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(LINE, axis=0), axis=1))]); ME = who('woman'); CAST = C.play(ME, 'halt', 'stand', fps=60, seconds=OFF + 1.2); WALK, STAND = C.Take(ME, 'walk'), C.Take(ME, 'stand')
walked = lambda t: LONG[-1] * min(1., max(0., (t - OFF) * PACE / LONG[-1])); ARRIVE = OFF + LONG[-1] / PACE; spot = lambda s: np.array([np.interp(s, LONG, LINE[:, k]) for k in (0, 1)])


def between(b, D0, X0, D1, X1, w):
    if w <= 0: return D0, X0
    if w >= 1: return D1, X1
    u, _, v = np.linalg.svd(D0 * (1 - w) + D1 * w); D = u @ v; return D, fk(b, D, X0[I['pelvis']] * (1 - w) + X1[I['pelvis']] * w)


def mine(t):
    D, X = Solid.back(CAST[min(len(CAST) - 1, int(round((t + .6 - BEGIN) * 60)))][1]); D, X = between(ME, np.asarray(D), np.asarray(X), *WALK.at(max(0, t - OFF)), ease((t - OFF + .1) / .4)); D, X = between(ME, D, X, *STAND.at(t), ease((t - ARRIVE + .3) / .5))
    s = walked(t); at = spot(s); d = spot(min(LONG[-1], s + .12)) - spot(max(0, s - .12)); along = math.atan2(d[1], d[0]); face = along * ease((t - OFF + .25) / .55); back = ease((t - ARRIVE + .25) / .8); face += (math.pi - .25 - face) * back
    return place(D, X, (*at, 0), face + math.pi / 2)


# ---- the two who come for them, on the world's clock
MEN = [('bigman', (1.18, .06), 0., math.pi), ('tallman', (3.75, 1.35), .31, math.pi + .33)]; RUN = [C.Take(who(k), 'run') for k, *_ in MEN]


def man(i, w):
    k, at, off, face = MEN[i]; go = 4.2 * (w - HOLD); D, X = RUN[i].at(w + off + 1); return place(D, X, (at[0] + go * math.cos(face), at[1] + go * math.sin(face), 0), face + math.pi / 2)


# ---- what a blast behind them has thrown, by MuJoCo
BOOM = HOLD - .42; BLAST = np.array([4.7, 3.0, -.3]); G = [('wooden_crate_01', (4.0, 2.5, .26), (.52, .52, .52), 18), ('wooden_crate_02', (5.2, 2.6, .22), (.70, .44, .44), 20), ('wooden_crate_01', (4.9, 3.6, .26), (.52, .52, .52), 18), ('Barrel_01', (4.2, 3.5, .44), (.58, .58, .88), 30)]
xml = '<mujoco><option timestep="0.002"/><default><geom friction="0.7 0.02 0.002" condim="4"/></default><worldbody><geom type="plane" size="40 40 1"/>' + ''.join(f'<body pos="{p[0]} {p[1]} {p[2]}" euler="0 0 {23 * i}"><freejoint/><geom type="box" size="{s[0] / 2} {s[1] / 2} {s[2] / 2}" mass="{m}"/></body>' for i, (_, p, s, m) in enumerate(G)) + '</worldbody></mujoco>'
m = mujoco.MjModel.from_xml_string(xml); d = mujoco.MjData(m); mujoco.mj_forward(m, d); rng = np.random.default_rng(4); LOG = []; last = world(END)
for k in range(int(last / .002) + 2):
    if k == int(BOOM / .002):
        for i, (_, p, _, kg) in enumerate(G):
            u = np.array(p) - BLAST; far = np.linalg.norm(u); d.qvel[6 * i:6 * i + 3] = u / far * 5.4 / max(.6, far) + [0, 0, 1.9]; d.qvel[6 * i + 3:6 * i + 6] = rng.normal(size=3) * 3.2
    LOG.append((d.xpos[1:].copy(), d.xquat[1:].copy())); mujoco.mj_step(m, d)
n = 260; u = rng.normal(size=(n, 3)); u[:, 2] = np.abs(u[:, 2]) * 1.5 + .3; u /= np.linalg.norm(u, axis=1)[:, None]; SPEED = u * rng.uniform(2.2, 7.6, (n, 1)); SIZE = .012 + .055 * rng.random(n) ** 3; SPIN = rng.normal(size=(n, 3)) * 7; FROM = BLAST * [1, 1, 0] + rng.normal(size=(n, 3)) * [.22, .22, 0] + [0, 0, .04]


def clods(w):
    t = max(0., w - BOOM); drag = 1 / (1 + .012 / SIZE); fall = (SPEED[:, 2] + np.sqrt(SPEED[:, 2] ** 2 + 2 * 9.81 * .04)) / 9.81; q = np.minimum(t, fall)[:, None]; at = FROM + SPEED * q * [1, 1, 1] - [0, 0, .5 * 9.81] * q * q; return at, SPIN * q, t > 0


# ---- the picture
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; R.sc = s; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 4; s.cycles.diffuse_bounces = 2; s.cycles.glossy_bounces = 2; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H
if 'THREADS' in os.environ: r.threads_mode = 'FIXED'; r.threads = int(os.environ['THREADS'])
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .6
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 2.6; su.data.angle = .012; su.data.color = (1, .90, .76); s.collection.objects.link(su); su.rotation_euler = Vector((.62, .55, -.55)).to_track_quat('-Z', 'Y').to_euler()


def scan(n, sc, bump, at='Position'):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); g = N.nodes.new('ShaderNodeNewGeometry' if at == 'Position' else 'ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (sc,) * 3; L(g.outputs[at], mp.inputs[0])
    def t(k, c): x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; x.projection = 'BOX'; x.projection_blend = .15; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    L(t('diff', 'sRGB'), b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = bump; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


bpy.ops.mesh.primitive_plane_add(size=600); bpy.context.object.data.materials.append(scan('brown_mud_leaves_01', .4, .7)); EARTH = scan('brown_mud_rocks_01', 2.2, 1., 'Object')
FIG = [R.Fig(ME)] + [R.Fig(who(k)) for k, *_ in MEN]
for o in FIG[0].o: o.pass_index = 49
THINGS = []
for n_, _, size, _ in G:
    b4 = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f'{P}{n_}/{n_}.gltf'); bpy.context.view_layer.update(); new = [o for o in bpy.data.objects if o not in b4 and o.type == 'MESH']; q = [o.matrix_world @ Vector(c) for o in new for c in o.bound_box]; lo = [min(p[k] for p in q) for k in range(3)]; hi = [max(p[k] for p in q) for k in range(3)]
    S = Matrix.Diagonal((*[size[k] / (hi[k] - lo[k]) for k in range(3)], 1)) @ Matrix.Translation([-(lo[k] + hi[k]) / 2 for k in range(3)]); THINGS.append([(o, S @ o.matrix_world) for o in new])
LUMP = []
for k in range(8):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=1); me = bpy.context.object.data; bpy.data.objects.remove(bpy.context.object); rn = np.random.default_rng(k); cut = rn.normal(size=(9, 3)); cut /= np.linalg.norm(cut, axis=1)[:, None]
    for v in me.vertices: c = np.array(v.co); c = c - sum(max(0, c @ q - .62) * q for q in cut); v.co = c * (1 + .06 * math.sin(9 * c[0] + 7 * c[1]) * math.cos(8 * c[2]))
    me.materials.append(EARTH); LUMP.append(me)
BITS = [bpy.data.objects.new('c', LUMP[i % 8]) for i in range(n)]
for o in BITS: s.collection.objects.link(o)
c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; c.location = CAM; c.rotation_euler = (Vector(TO) - Vector(CAM)).to_track_quat('-Z', 'Y').to_euler(); c.data.lens = LENS; c.data.clip_end = 2000
v = s.view_layers[0]; v.use_pass_z = True; v.use_pass_object_index = True; r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '16'; r.image_settings.exr_codec = 'ZIP'; os.makedirs(WK + '/plates', exist_ok=True)
json.dump(dict(cam=CAM, to=TO, lens=LENS, w=W, h=H, fps=FPS, stop=STOP, runs=RUNS, begin=BEGIN, frm=[0, 0, 1.2], back=[*map(float, WAY[-1]), 1.2]), open(WK + '/film.json', 'w'))
pick = range(N) if a[4] == 'all' else range(int(a[4].split('-')[0]), min(N, int(a[4].split('-')[1]) + 1)) if '-' in a[4] else [int(x) for x in a[4].split(',')]
for f in pick:
    t = T[f]; w_ = world(t); FIG[0].set(*mine(t))
    for i in range(len(MEN)): FIG[i + 1].set(*man(i, w_))
    at, turn = LOG[min(len(LOG) - 1, int(w_ / .002))]
    for i, th in enumerate(THINGS):
        M = Matrix.Translation(at[i]) @ Quaternion(turn[i]).to_matrix().to_4x4()
        for o, S in th: o.matrix_world = M @ S
    at, turn, on = clods(w_)
    for i, o in enumerate(BITS): o.location = at[i]; o.rotation_euler = turn[i]; o.scale = (SIZE[i],) * 3; o.hide_render = not on
    r.filepath = f'{WK}/plates/{f:04d}.exr'; bpy.ops.render.render(write_still=True); print('FRAME', f, flush=True)
