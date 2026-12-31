"""The film of what hangs limp on a severed head: jaw, tongue, ears (docs/design/loose-things.md, "What hangs"). Moved by the game's
own code (film_sim.cpp: readLimbs, addJointed, readHangs, hang), drawn by Blender from pieces cut from the pawns' own bodies.
  blender -b -P film_slack.py -- <work folder> prep | shots <frame ...> | part <i> <n>
The work folder: film_sim and tongue (GoreTongue.h as a program), p/<who>_<piece>.blend and .npz (points, weights to its bones, how far
each point goes with its shapes), ground pictures and a sky."""
import bpy, math, os, random, subprocess, sys
import numpy as np
from mathutils import Matrix, Quaternion, Vector
W = sys.argv[sys.argv.index('--') + 1:]; WORK = W[0]; HERE = os.path.dirname(os.path.abspath(__file__)); FPS = 24; LONG = 4.6
WHO = os.environ.get('SLACK_WHO', 'snake_head,wolf_head,man_head,wolf_arm').split(','); WAYS = ('jaw', 'tonguehang', 'tongueside', 'earbackl', 'earbackr'); LOW = .55
bpy.ops.wm.read_factory_settings(use_empty=True); S = bpy.context.scene
link = S.collection.objects.link


def nodes(m): m.use_nodes = True; return m.node_tree


class Thing:
    def __init__(s, name):
        z = np.load(f'{WORK}/p/{name}.npz'); s.name = name; s.bones = [str(b) for b in z['bones']]; s.par, s.at = z['par'], z['at']; s.m = []
        with bpy.data.libraries.load(f'{WORK}/p/{name}.blend') as (a, b): b.objects = a.objects
        for o in b.objects:
            link(o); k = o.name.split('.')[0]; d = {w: z[f'{k}/{w}'].astype(float) for w in WAYS + ('reach',) if f'{k}/{w}' in z}; w = z[f'{k}/w'].astype(float); r = z[f'{k}/co'].astype(float)
            if o.data.shape_keys: o.shape_key_clear()
            if 'eyes' in k and name.startswith('man'): b_ = nodes(bpy.data.materials.new('eye')); i_ = b_.nodes.new('ShaderNodeTexImage'); i_.image = bpy.data.images.load(os.environ['SLACK_EYE']); b_.links.new(i_.outputs[0], b_.nodes['Principled BSDF'].inputs['Base Color']); b_.nodes['Principled BSDF'].inputs['Roughness'].default_value = .12; o.data.materials.clear(); o.data.materials.append(bpy.data.materials['eye'])
            hard = np.ones(len(r), bool)
            if k.endswith('parts'):   # fur, whiskers and the tongue give way under it (ASeveredPieceActor::GetSkinPoints)
                me = o.data; uv = np.empty(len(me.loops) * 2, 'f4'); me.uv_layers[2].data.foreach_get('uv', uv); li = np.empty(len(me.loops), int); me.loops.foreach_get('vertex_index', li); q = np.zeros(len(r)); q[li] = np.round(uv[::2]); hard = np.isin(q % 10, (1, 2, 3))
            s.m.append([o, r, w / np.maximum(w.sum(1, keepdims=True), 1e-6), d, hard, 'eyes' in k or 'cap' in k])
        s.head = s.bones.index('head') if 'head' in s.bones else -1; s.made = None
        if s.head >= 0 and not any('tonguehang' in m[3] and np.abs(m[3]['tonguehang']).max() > .001 for m in s.m): s.tongue()

    def tongue(s):
        P = np.concatenate([m[1][n > .5 * n.max()] for m in s.m if 'jaw' in m[3] for n in [np.linalg.norm(m[3]['jaw'], axis=1)]]) * 100; i, o = f'{WORK}/{s.name}_jaw.txt', f'{WORK}/{s.name}_tongue.txt'
        open(i, 'w').write(f'0 -1 0 0 0 1 {len(P)}\n' + '\n'.join('%f %f %f' % tuple(p) for p in P)); subprocess.run([WORK + '/tongue', i, o], check=True); L = open(o).read().split('\n'); h = L[0].split(); n, t = int(h[0]), int(h[1])
        A = np.array([[float(x) for x in l.split()] for l in L[1:1 + n]]); T = [tuple(int(x) for x in l.split()) for l in L[1 + n:1 + n + t]]; me = bpy.data.meshes.new('tongue'); me.from_pydata((A[:, :3] / 100).tolist(), [], T); me.polygons.foreach_set('use_smooth', [True] * t)
        c = me.color_attributes.new('Col', 'FLOAT_COLOR', 'POINT'); c.data.foreach_set('color', np.c_[A[:, 3:6], np.ones(n)].astype('f4').ravel()); b = nodes(bpy.data.materials.new('tongue')); me.materials.append(bpy.data.materials['tongue']); p = b.nodes['Principled BSDF']
        q = b.nodes.new('ShaderNodeVertexColor'); q.layer_name = 'Col'; b.links.new(q.outputs[0], p.inputs['Base Color']); p.inputs['Roughness'].default_value = .38; p.inputs['Coat Weight'].default_value = .5; p.inputs['Coat Roughness'].default_value = .15; p.inputs['Subsurface Weight'].default_value = .15; p.inputs['Subsurface Scale'].default_value = .004
        v = b.nodes.new('ShaderNodeTexVoronoi'); v.inputs['Scale'].default_value = 900; u = b.nodes.new('ShaderNodeBump'); u.inputs['Distance'].default_value = .0004; u.inputs['Strength'].default_value = .6; b.links.new(v.outputs[0], u.inputs['Height']); b.links.new(u.outputs[0], p.inputs['Normal'])
        o = bpy.data.objects.new('tongue', me); link(o); lip = np.array([float(x) for x in h[11:14]]); ref = max((m for m in s.m if 'jaw' in m[3]), key=lambda m: np.linalg.norm(m[3]['jaw'], axis=1).max()); goes = ref[3]['jaw'][np.linalg.norm(ref[3]['jaw'], axis=1).argmax()]
        w = np.zeros((n, len(s.bones))); w[:, s.head] = 1; s.m.append([o, A[:, :3] / 100, w, dict(jaw=A[:, 13:14] * goes, tonguehang=A[:, 7:10] / 100, tongueside=A[:, 10:13] / 100), np.zeros(n, bool), False]); s.made = [np.array([float(x) for x in h[i:i + 3]]) / 100 for i in (2, 5, 8)]

    def script(s):
        P, B = [], []
        for o, r, w, d, hard, _ in s.m:
            q = r + LOW * d.get('jaw', 0) + d.get('earbackl', 0) + d.get('earbackr', 0); P.append(q[hard]); B.append(w[hard].argmax(1))
        P, B = np.concatenate(P), np.concatenate(B); out = [f'bones {s.name} {len(s.bones)}']
        for i, b in enumerate(s.bones):
            p = P[B == i][::3]; out.append(f'{b} {s.par[i]} %.5f %.5f %.5f {len(p)}' % tuple(s.at[i])); out += ['%.5f %.5f %.5f' % tuple(q) for q in p]
        sh = []
        for way in WAYS:
            best = None
            for o, r, w, d, _, _ in s.m:
                if way not in d: continue
                g = d[way] - (d['reach'] if way == 'tonguehang' and 'reach' in d else 0); n = np.linalg.norm(g, axis=1); i = n.argmax()
                if n[i] > .002 and (best is None or n[i] > best[0]): best = (n[i], int(w[i].argmax()), r[i] + (d['reach'][i] if way == 'tonguehang' and 'reach' in d else 0), g[i], [] if 'reach' in d and way == 'tonguehang' else [(*r[j], *g[j]) for j in np.nonzero(n > .5 * n.max())[0]])
            if best and way.startswith('tongue') and s.made: best = (0, s.head, s.made[0], s.made[1 if way == 'tonguehang' else 2], [])
            if best: sh.append((way, best))
        s.ways = [w for w, _ in sh]; name = dict(jaw='jawOpen', tonguehang='tongueHang', tongueside='tongueSide', earbackl='earBackL', earbackr='earBackR')
        return out + [f'slack {s.name} {len(sh)}'] + [f'{name[w]} {b[1]} ' + ' '.join('%.5f' % x for x in (*b[2], *b[3])) + f' {len(b[4])}\n' * 1 + '\n'.join(' '.join('%.5f' % x for x in p) for p in b[4]) for w, b in sh]

    def pose(s, parts, on):
        M = np.array([np.array(Matrix.Translation(a) @ Quaternion((q[3], q[0], q[1], q[2])).to_matrix().to_4x4()) for a, q in parts])[s.part_of]; on = dict(zip(s.ways, on))
        for o, r, w, d, _, _ in s.m:
            v = r.copy(); [v.__iadd__(d[k] * on[k]) for k in on if k in d]
            if 'reach' in d and 'tonguehang' in on: v += d['reach'] * (1 - min(max(on['tonguehang'], 0), 1))
            v = np.einsum('vb,bij,vj->vi', w, M[:, :3], np.c_[v, np.ones(len(v))], optimize=True); o.data.vertices.foreach_set('co', v.astype('f4').ravel()); o.data.update()


def turned(*e): q = Quaternion((0, 0, 1), e[2]) @ Quaternion((0, 1, 0), e[1]) @ Quaternion((1, 0, 0), e[0]); return '%f %f %f %f' % (q.x, q.y, q.z, q.w)


START = __import__('json').load(open(WORK + '/start.json'))   # each one's start: seconds, place, turn (radians), speed and spin


def light():
    w = bpy.data.worlds.new('w'); S.world = w; t = nodes(w); e = t.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(os.environ['SLACK_SKY']); t.links.new(e.outputs[0], t.nodes['Background'].inputs[0]); t.nodes['Background'].inputs[1].default_value = float(os.environ.get('SLACK_LIGHT', '.8'))
    l = bpy.data.lights.new('sun', 'SUN'); l.energy = 2.6; l.angle = .03; l.color = (1, .93, .82); o = bpy.data.objects.new('sun', l); o.rotation_euler = (math.radians(50), math.radians(8), math.radians(-38)); link(o)
    me = bpy.data.meshes.new('g'); me.from_pydata([(-6, -6, 0), (6, -6, 0), (6, 6, 0), (-6, 6, 0)], [], [(0, 1, 2, 3)]); g = bpy.data.objects.new('g', me); link(g); m = bpy.data.materials.new('g'); me.materials.append(m); t = nodes(m); p = t.nodes['Principled BSDF']; c = t.nodes.new('ShaderNodeTexCoord'); k = t.nodes.new('ShaderNodeMapping'); k.inputs['Scale'].default_value = (.8, .8, .8); t.links.new(c.outputs['Object'], k.inputs[0])
    def pic(n, col): i = t.nodes.new('ShaderNodeTexImage'); i.image = bpy.data.images.load(f'{os.environ["SLACK_GROUND"]}/g_{n}.jpg'); i.image.colorspace_settings.name = 'sRGB' if col else 'Non-Color'; t.links.new(k.outputs[0], i.inputs[0]); return i.outputs[0]
    t.links.new(pic('diff', True), p.inputs['Base Color']); t.links.new(pic('rough', False), p.inputs['Roughness']); n = t.nodes.new('ShaderNodeNormalMap'); t.links.new(pic('nor_gl', False), n.inputs[1]); t.links.new(n.outputs[0], p.inputs['Normal'])
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); link(cam); S.camera = cam; r = S.render; r.engine = 'CYCLES'; r.resolution_x, r.resolution_y, S.cycles.samples = [int(x) for x in os.environ.get('SLACK_SIZE', '1120 630 20').split()]; S.cycles.use_denoising = True; S.cycles.adaptive_threshold = .04; S.cycles.max_bounces = 6
    r.use_persistent_data = True; r.image_settings.file_format = 'JPEG'; r.image_settings.quality = 93; S.view_settings.exposure = float(os.environ.get('SLACK_EXPOSE', '.25')); return cam


def camera(cam, f):
    t = f / FPS; e = min(max((t - 2.1) / 2.1, 0), 1); e = e * e * (3 - 2 * e); at = Vector((-.08, .0, .24)).lerp(Vector((-.10, -.02, .10)), e); d = 2.3 - .85 * e; q = Vector((math.sin(-.10 + .18 * e), -math.cos(-.10 + .18 * e), .34 + .04 * e)).normalized(); cam.data.lens = 42; cam.location = at + q * d; cam.rotation_euler = q.to_track_quat('Z', 'Y').to_euler()


T = [Thing(n) for n in WHO]; TXT = [t.script() for t in T]
if W[1] == 'prep':
    out = [l for x in TXT for l in x] + [f'take drop {LONG} {FPS}']
    for t in T: g, at, e, v = START[t.name]; out += [f'put {t.name} {t.name} flesh 0 {at[0]} {at[1]} {at[2]} {turned(*e)}', f'fling {t.name} {g} {v}']
    open(WORK + '/slack.txt', 'w').write('\n'.join(out) + '\n'); r = subprocess.run([WORK + '/film_sim', os.path.join(HERE, '../../data'), WORK + '/slack.txt', WORK + '/slack_motion.txt'], capture_output=True, text=True); open(WORK + '/slack_said.txt', 'w').write(r.stdout); print(r.stdout[-3000:], r.stderr); W[1:] = ['shots'] + W[2:]
for l in open(WORK + '/slack_said.txt'):
    w = l.split()
    for t in T:
        if len(w) > 2 and w[1] == 'partOf' and w[0] == t.name: t.part_of = [int(x) for x in w[2:]]
M, H = {}, {}
for l in open(WORK + '/slack_motion.txt'):
    w = l.split()
    if w[0] == 'take': continue
    if w[0] == 'hung': H[w[1], int(w[2])] = [float(x) for x in w[3:]]; continue
    v = [float(x) for x in w[2:]]; M.setdefault((w[0].partition('.')[0], int(w[1])), []).append((v[:3], v[3:7]))
cam = light(); LAST = int(LONG * FPS) - 1


def frame(f, to):
    for t in T:
        t.pose(M[t.name, f], H.get((t.name, f), [])); on = f / FPS >= START[t.name][0] - 1e-6
        for m in t.m: m[0].hide_render = not on
        if f == LAST:
            low = min(float(np.array([v.co.z for v in m[0].data.vertices])[m[4]].min()) for m in t.m if m[4].any()); print('REST', t.name, 'lowest point %.1f mm over the ground' % (low * 1000), dict(zip(t.ways, H.get((t.name, f), []))))
            if os.environ.get('SLACK_DEEP'):
                for m in t.m:
                    z = np.array([v.co.z for v in m[0].data.vertices]); z[~m[4]] = 9; i = z.argsort()[:4]; print('   ', m[0].name, (z[i] * 1000).round(1), m[1][i[0]].round(3), 'on', [(t.bones[b], round(m[2][i[0], b], 2)) for b in np.nonzero(m[2][i[0]] > .05)[0]], m[3]['jaw'][i[0]].round(3) if 'jaw' in m[3] else '')
    camera(cam, f); S.render.filepath = to; bpy.ops.render.render(write_still=True)


os.makedirs(WORK + '/slack', exist_ok=True)
if W[1] == 'faces':   # each head as it would hang held upright, close, to see how its tongue lies
    for t in T:
        if t.head < 0: continue
        for o in T: [setattr(m[0], 'hide_render', o is not t) for m in o.m]
        up = [([0, 0, 1], [0, 0, 0, 1])] * (max(t.part_of) + 1); t.pose(up, [dict(jaw=.6, tonguehang=.6, tongueside=.3, earbackl=.3, earbackr=.3)[w] for w in t.ways]); at = Vector(np.concatenate([m[1] for m in t.m if 'eyes' in m[0].name]).mean(0)) + Vector((0, 0, .95)); q = Vector((-.5, -1, .1)).normalized(); cam.data.lens = 60; cam.location = at + q * .75; cam.rotation_euler = q.to_track_quat('Z', 'Y').to_euler(); S.render.filepath = f'{WORK}/face_{t.name}.jpg'; bpy.ops.render.render(write_still=True)
elif W[1] == 'shots':
    for f in W[2:]: frame(int(f), f'{WORK}/slack_{int(f):03d}.jpg')
else:
    i, n = int(W[2]), int(W[3])
    for f in range(LAST + 1):
        p = f'{WORK}/slack/{f:04d}.jpg'
        if f % n == i and not os.path.exists(p): frame(f, p)
