"""Plates for a film of the dimensional door: blender -b -P film.py -- <work> <width> <height> <samples> <frames: all or a,b,c or first-last>
Somebody runs into one end and out of the other, 30 m off; then a crate is thrown after them. Three plates a frame: the picture, and what the second
eye of each end sees (the camera, moved as the ends lie to one another, as UPortalSubsystem has it). <work>/ph: free Poly Haven scans
(brown_mud_leaves_01, wooden_crate_01/02, sky.hdr). PAIR_WORK as for tools/spellfx/casting.py. comp.py lays the look over them."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair', HERE + '/../spellfx']
import bpy
import mujoco
from mathutils import Matrix, Quaternion, Vector
import casting as C
import rend as R
from cast import who
from pose import place
a = sys.argv[sys.argv.index('--') + 1:]; WK, W, H, SPP = a[0], int(a[1]), int(a[2]), int(a[3]); P = WK + '/ph/'
FPS = 24; END = 6.; N = int(END * FPS); RAD = 1.5; LENS = 30.; OPENS, SHUTS = .25, 5.35
A, B = np.array([0, 0, 1.35]), np.array([14., 24, 1.35]); SHIFT = B - A
ease = C.ease; opened = lambda t: (1 - (1 - min(1., max(0., (t - OPENS) / .4))) ** 3) * (1 - ease((t - SHUTS) / .35))


def eye(t):  # it walks a little way round the ball, so that one sees it is a ball and no disc
    g = math.radians(-100 + 20 * ease(t / END)); return np.array([7.2 * math.cos(g), 7.2 * math.sin(g), 1.75 + .1 * math.sin(t)]), np.array([.9, 0, 1.3])


# ---- the runner
ME = who('woman'); RUN = C.Take(ME, 'run'); FACE = math.radians(63); GO = np.array([math.cos(FACE), math.sin(FACE)]); V = 4.2; THERE = 2.0  # when their middle is in the ball's middle
CROSS = THERE - RAD / V


def runner(t):
    at = GO * V * (t - THERE); through = t >= CROSS
    if through: at = at + SHIFT[:2]
    D, X = RUN.at(t); return place(D, X, (at[0], at[1], 0), FACE + math.pi / 2), through


# ---- the crates: a stack by the far end, and the one that is thrown
STACK = [('wooden_crate_01', (17.1, 30.2, .45), .9, 14), ('wooden_crate_02', (15.8, 30.9, .35), .7, -20), ('wooden_crate_01', (16.8, 30.3, 1.3), .8, 38), ('wooden_crate_02', (11.9, 29.4, .35), .7, 52), ('wooden_crate_01', (19.7, 28.6, .45), .9, -8)]
SIZE = .55; T0 = 2.75; m = mujoco.MjModel.from_xml_string(f'<mujoco><option timestep="0.002"/><default><geom friction="0.8 0.02 0.002" condim="4"/></default><worldbody><geom type="plane" size="80 80 1"/><body pos="-3.6 -5.2 1.5"><freejoint/><geom type="box" size="{SIZE/2} {SIZE/2} {SIZE/2}" mass="20"/></body></worldbody></mujoco>')
d = mujoco.MjData(m); d.qvel[:] = [3.6, 5.3, 4.6, 2.5, -3, 1.5]; LOG = []; gone = False
for k in range(int((END - T0) / .002) + 2):
    LOG.append((d.xpos[1].copy(), d.xquat[1].copy()) if k else (np.array([-3.6, -5.2, 1.5]), np.array([1, 0, 0, 0.])))
    if not gone and np.linalg.norm(d.qpos[:3] - A) < RAD: d.qpos[:3] += SHIFT; gone = True; print('CRATE THROUGH', T0 + k * .002, flush=True)
    mujoco.mj_step(m, d)

# ---- the picture
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; R.sc = s; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 3; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .6
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 2.6; su.data.angle = .012; su.data.color = (1, .90, .76); s.collection.objects.link(su); su.rotation_euler = Vector((.62, .45, -.55)).to_track_quat('-Z', 'Y').to_euler()


def scan(n, sc, bump):
    mt = bpy.data.materials.new(n); mt.use_nodes = True; Q = mt.node_tree; L = Q.links.new; b = next(x for x in Q.nodes if x.type == 'BSDF_PRINCIPLED'); g = Q.nodes.new('ShaderNodeNewGeometry'); mp = Q.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (sc,) * 3; L(g.outputs['Position'], mp.inputs[0])
    def t(k, c): x = Q.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg', check_existing=True); x.image.colorspace_settings.name = c; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    L(t('diff', 'sRGB'), b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = Q.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = bump; bu.inputs['Distance'].default_value = .02; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return mt


bpy.ops.mesh.primitive_plane_add(size=600); bpy.context.object.data.materials.append(scan('brown_mud_leaves_01', .4, .7))
FIG = R.Fig(ME)
for o in FIG.o: o.pass_index = 49


def crate(n_, size):
    b4 = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f'{P}{n_}/{n_}.gltf'); bpy.context.view_layer.update(); new = [o for o in bpy.data.objects if o not in b4 and o.type == 'MESH']; q = [o.matrix_world @ Vector(c) for o in new for c in o.bound_box]; lo = [min(p[k] for p in q) for k in range(3)]; hi = [max(p[k] for p in q) for k in range(3)]
    S = Matrix.Diagonal((*[size / (hi[k] - lo[k]) for k in range(3)], 1)) @ Matrix.Translation([-(lo[k] + hi[k]) / 2 for k in range(3)]); return [(o, S @ o.matrix_world) for o in new]


def put(th, M):
    for o, S in th: o.matrix_world = M @ S


for n_, at, size, deg in STACK: put(crate(n_, size), Matrix.Translation(at) @ Matrix.Rotation(math.radians(deg), 4, 'Z'))
BOX = crate('wooden_crate_01', SIZE)
for o, _ in BOX: o.pass_index = 49
c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; c.data.lens = LENS; c.data.clip_end = 2000
v = s.view_layers[0]; v.use_pass_z = True; v.use_pass_object_index = True; r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '16'; r.image_settings.exr_codec = 'ZIP'; os.makedirs(WK + '/plates', exist_ok=True)
J = dict(w=W, h=H, fps=FPS, lens=LENS, ends=[[*map(float, A), RAD], [*map(float, B), RAD]], frames=[])
for f in range(N): t = f / FPS; e_, to = eye(t); J['frames'].append(dict(t=t, eye=[*map(float, e_)], to=[*map(float, to)], open=opened(t)))
json.dump(J, open(WK + '/film.json', 'w'))
pick = range(N) if a[4] == 'all' else range(int(a[4].split('-')[0]), min(N, int(a[4].split('-')[1]) + 1)) if '-' in a[4] else [int(x) for x in a[4].split(',')]
for f in pick:
    if os.path.exists(f'{WK}/plates/{f:04d}_1.exr'): continue
    t = f / FPS; (D, X), _ = runner(t); FIG.set(D, X); k = int((t - T0) / .002); at, turn = LOG[max(0, min(len(LOG) - 1, k))]
    put(BOX, Matrix.Translation(at if k >= 0 else (0, -60, 1)) @ Quaternion(turn).to_matrix().to_4x4())
    e_, to = eye(t); fwd = to - e_; fwd /= np.linalg.norm(fwd); rgt = np.cross(fwd, [0, 0, 1.]); rgt /= np.linalg.norm(rgt); up = np.cross(rgt, fwd); kx = 18 / LENS; ky = kx * H / W
    c.rotation_euler = Vector(fwd).to_track_quat('-Z', 'Y').to_euler()
    for i, (mid, move) in enumerate(((None, 0 * SHIFT), (A, SHIFT), (B, -SHIFT))):
        c.location = e_ + move; r.use_border = mid is not None; r.use_crop_to_border = False; c.data.clip_start = .1
        if mid is not None:
            if opened(t) <= 0: continue
            q = mid - e_; z = q @ fwd; x, y, h = q @ rgt / z / kx * .5 + .5, q @ up / z / ky * .5 + .5, RAD * 1.12 / z / kx * .5; c.data.clip_start = max(.1, z - RAD - .45)
            r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = max(0, x - h), min(1, x + h), max(0, y - h * W / H), min(1, y + h * W / H)
        r.filepath = f'{WK}/plates/{f:04d}_{i}.exr' if i else f'{WK}/plates/{f:04d}_m.exr'; bpy.ops.render.render(write_still=True)
    print('FRAME', f, flush=True)
