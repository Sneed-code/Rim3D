"""The second film of the rule for loose things: an arm, a leg and a dead pig bend at their own joints when thrown, kicked and
driven over, and the car rocks on its springs. Moved by the game's own code (film_sim.cpp: readLimbs, addJointed, stepRide),
drawn by Blender. docs/design/loose-things.md "The film". Needs what film.py needs, and LOOSE_WORK/pig.glb:
"Pig" by bokadigimon (Sketchfab, CC BY 4.0), from the Objaverse set on Hugging Face (glbs/000-023/6d78fe9c...).
  blender -b -P film_limp.py -- prep [take:frame ...] | shots take:frame ... | part <i> <n>"""
import json, math, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import film_things as T
from film_things import *
import cast, rend
sys.path.insert(0, HERE)   # (tools/mocap/pair has a film.py too)
import film as F1
from body import BONES
FPS = 24; I = {b: i for i, b in enumerate(BONES)}; NAMES = ('arm', 'leg', 'pig'); KG = dict(arm=4.2, leg=13, pig=62)
R, LEGS, LANE = .43, [(1.38, .74), (1.38, -.74), (-1.32, .74), (-1.32, -.74)], -.74
FAST, SLOW = 7.0, 1.7


class Limp:
    """Meshes on a skeleton, each part moved whole by the rule and the skin between two parts by both, as the game skins it."""
    def finish(s, bones, parents, at):
        s.names, s.parents, s.at = bones, parents, at
        s.rest = [np.array([v.co[:] for v in o.data.vertices]) for o in s.o]
        for w in s.w: w /= np.maximum(w.sum(1, keepdims=True), 1e-6)

    def script(s, name):
        out = [f'bones {name} {len(s.names)}']; P = np.concatenate(s.rest); W = np.concatenate(s.w); most = W.argmax(1)
        for i, b in enumerate(s.names):
            p = P[most == i]; p = p[::max(1, len(p) // 400)]
            out.append(f'{b.replace(" ", "_")} {s.parents[i]} %.5f %.5f %.5f {len(p)}' % tuple(s.at[i])); out += ['%.5f %.5f %.5f' % tuple(q) for q in p]
        return out

    def pose(s, parts):
        """parts: each part's place and turn, the model's own origin moved so."""
        M = np.array([np.array(Matrix.Translation(a) @ Quaternion((q[3], q[0], q[1], q[2])).to_matrix().to_4x4()) for a, q in parts])[s.part_of]
        for o, r, w in zip(s.o, s.rest, s.w):
            h = np.concatenate([r, np.ones((len(r), 1))], 1); v = np.einsum('vb,bij,vj->vi', w, M[:, :3], h, optimize=True)
            o.data.vertices.foreach_set('co', v.astype('f4').ravel()); o.data.update()

    def show(s, on):
        for o in s.o: o.hide_render = not on


class Cut(Limp):
    """An arm or a leg cut from a dressed body as film.py cuts it, with all the bones below the cut."""
    def __init__(s, body, which, side, share, half, seed, size):
        H = body['head']; pre = dict(arm=('upperarm', 'lowerarm', 'hand', 'thumb', 'index', 'middle', 'ring', 'pinky'), leg=('thigh', 'calf', 'foot', 'ball'))[which]
        mine = [n for n, b in enumerate(BONES) if b.endswith('_' + side) and b.startswith(pre)]; u, l = H[mine[0]], H[mine[1]]
        along = (u - l) / np.linalg.norm(u - l); at = u + (l - u) * share; s.o, s.w, ring = [], [], []; a, n = Vector(at), Vector(along)
        for p in body['parts']:
            ok = p['W'][:, mine].sum(1) > .5; k = ok[p['f']].all(1); f = p['f'][k]; uvf = p['uv'][k]
            if not len(f): continue
            tri = f[:, 3] == f[:, 0]; F = [list(map(int, q[:3] if t else q)) for q, t in zip(f, tri)]; used = sorted({i for q in F for i in q}); back = {v: i for i, v in enumerate(used)}
            me = bpy.data.meshes.new(p['name']); me.from_pydata([tuple(p['v'][i]) for i in used], [], [[back[i] for i in q] for q in F]); uv = me.uv_layers.new()
            uv.data.foreach_set('uv', np.concatenate([p['tc'][q[:3]] if t else p['tc'][q] for q, t in zip(uvf, tri)]).astype('f4').ravel())
            for j, b in enumerate(mine): me.attributes.new(f'w{j}', 'FLOAT', 'POINT').data.foreach_set('value', p['W'][used][:, b].astype('f4'))
            bm = bmesh.new(); bm.from_mesh(me)
            if len(used) < 6000: bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=1, smooth=1.0, use_grid_fill=True)
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=a, plane_no=n, clear_outer=True)
            edge = [v for v in bm.verts if abs((v.co - a).dot(n)) < 1e-4]
            if edge: ring.append([v.co.copy() for v in edge])
            for v in edge: q = (v.co - a) * 45; v.co -= n * (.007 + .016 * noise.noise(q) + .01 * noise.noise(q * 3.1))
            bm.to_mesh(me); bm.free()
            if not len(me.vertices): continue
            me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); me.materials.append(rend.texmat(p)); soak(me.materials[0], a - Vector(at + (l - u) * .5), n, .07)
            o = link(bpy.data.objects.new(p['name'], me)); s.o.append(o); w = np.zeros((len(me.vertices), len(mine)))
            for j in range(len(mine)): q = np.zeros(len(me.vertices), 'f4'); me.attributes[f'w{j}'].data.foreach_get('value', q); w[:, j] = q
            s.w.append(w)
        ring = max(ring, key=len); c = sum(ring, Vector()) / len(ring); k = cap([c + (v - c) * size - n * .004 for v in ring], n, 1, half, seed); s.o.append(k)
        w = np.zeros((len(k.data.vertices), len(mine))); w[:, 0] = 1; s.w.append(w); m = Vector(at + (l - u) * .5)
        for o in s.o: o.data.transform(Matrix.Translation(-m))
        for o in s.o[:-1]:   # the blood stays on the cloth it soaked, however the limb bends
            c = np.zeros(len(o.data.vertices) * 3, 'f4'); o.data.vertices.foreach_get('co', c); o.data.attributes.new('rest', 'FLOAT_VECTOR', 'POINT').data.foreach_set('vector', c); t = o.data.materials[0].node_tree
            q = t.nodes.new('ShaderNodeAttribute'); q.attribute_name = 'rest'
            for l in [l for l in t.links if l.from_node.type == 'TEX_COORD' and l.from_socket.name == 'Object']: to = l.to_socket; t.links.remove(l); t.links.new(q.outputs['Vector'], to)
        par = [mine.index(I[F1.man_parent(BONES[b])]) if i else -1 for i, b in enumerate(mine)]; s.finish([BONES[b] for b in mine], par, [H[b] - np.array(m) for b in mine])


class Beast(Limp):
    """A rigged model as it was made, on the ground, nose along +x, `long` metres."""
    def __init__(s, path, long):
        was = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=path); new = [o for o in bpy.data.objects if o not in was]
        rig = next(o for o in new if o.type == 'ARMATURE'); s.o = [o for o in new if o.type == 'MESH' and o.vertex_groups and len(o.data.vertices) > 60]
        if rig.animation_data: rig.animation_data_clear()
        for b in rig.pose.bones: b.matrix_basis = Matrix()
        bpy.context.view_layer.update(); names = [b.name for b in rig.data.bones]; order = []
        def go(b): order.append(b.name); [go(c) for c in b.children]
        for b in rig.data.bones:
            if b.parent is None: go(b)
        at = {b.name: rig.matrix_world @ b.head_local for b in rig.data.bones}; s.w = []
        for o in s.o:
            w = np.zeros((len(o.data.vertices), len(order))); g = {v.index: order.index(v.name) for v in o.vertex_groups if v.name in order}
            for v in o.data.vertices:
                for q in v.groups:
                    if q.group in g: w[v.index, g[q.group]] += q.weight
            s.w.append(w); o.data = o.data.copy(); o.data.transform(o.matrix_world); o.modifiers.clear(); o.parent = None; o.matrix_world = Matrix(); o.animation_data_clear(); o.shape_key_clear() if o.data.shape_keys else None
        for o in new:
            if o not in s.o: o.hide_render = True
        P = np.concatenate([[v.co[:] for v in o.data.vertices] for o in s.o]); lo, hi = P.min(0), P.max(0); headish = next(b for b in order if 'head' in b.lower()); d = np.array(at[headish]) - (lo + hi) / 2; ax = 0 if hi[0] - lo[0] > hi[1] - lo[1] else 1
        turn = {(0, 1): 0, (0, -1): math.pi, (1, 1): -math.pi / 2, (1, -1): math.pi / 2}[(ax, 1 if d[ax] > 0 else -1)]; k = long / (hi - lo)[ax]; mid = Vector(((lo + hi) / 2)[:2].tolist() + [lo[2] + (hi - lo)[2] * .55])
        fix = Matrix.Rotation(turn, 4, 'Z') @ Matrix.Scale(k, 4) @ Matrix.Translation(-mid)
        for o in s.o: o.data.transform(fix)
        par = [order.index(rig.data.bones[b].parent.name) if rig.data.bones[b].parent else -1 for b in order]; s.finish(order, par, [np.array(fix @ at[b]) for b in order])


def turned(*e): q = Quaternion((0, 0, 1), e[2]) @ Quaternion((0, 1, 0), e[1]) @ Quaternion((1, 0, 0), e[0]); return '%f %f %f %f' % (q.x, q.y, q.z, q.w)


def car_x(take, t): return -6 + FAST * (t - 2.0) if take == 'fast' else -3.2 + SLOW * (t - 2.0)


def script(things, man):
    out = []; step = 1 / 96
    for n in NAMES: out += things[n].script(n)
    def put(n, x, y, z, *e): out.append(f'put {n} {n} flesh {KG[n]} {x} {y} {z} {turned(*e)}')
    # Thrown in from the left, one after the other.
    out.append(f'take throw 4.4 {FPS}')
    for n, t, at, e, v in (('arm', .02, (-3.0, -.75, 1.5), (.4, .2, .6), '3.1 .1 1.6  1 6 2'), ('leg', .4, (-3.4, -.1, 1.5), (.2, 1.0, .3), '3.3 0 1.7  .5 -3 1.5'), ('pig', .85, (-3.9, .8, 1.2), (.3, .2, .5), '4.7 0 2.1  1.4 1.2 .8')):
        put(n, *at, *e); out.append(f'fling {n} {t} {v}')
    out += ['knock arm .1  0 2.5 1.2  .25 0 0', 'knock leg .5  9 6 0  0 0 -.3', 'knock pig .95  25 40 20  .4 0 0']
    foot = lambda t, h: (lambda D, X: X[I['foot_r']] * .45 + X[I['ball_r']] * .55)(*F1.kicker(man, t, h))
    for n in NAMES:
        out.append(f'take kick_{n} 4.2 {FPS}'); a = foot(.5, n == 'pig'); put(n, a[0] + dict(arm=.26, leg=.29, pig=.4)[n], a[1] + dict(arm=.1, leg=-.02, pig=0)[n], dict(arm=.3, leg=.35, pig=.36)[n], *dict(arm=(.4, 0, 1.4), leg=(1.5, .3, .1), pig=(-1.45, 0, 1.3))[n]); out.append(f'fling {n} 0 0 0 0  0 0 0')
        for k in range(int(.34 / step), int(.8 / step)):
            a, b = foot(k * step, n == 'pig'), foot((k + 1) * step, n == 'pig'); v = (b - a) / step; t = 2 + k * step
            out.append('push %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f 0 .14 .05 .11 6 2000' % (t, t + step, a[0], a[1], max(0, a[2] - .07), *v))
    # Driven over, at speed and at a crawl.
    for take in ('fast', 'slow'):
        out.append(f'take {take} 6.2 {FPS}'); out.append(f'car 1700 2.34 .88 .3 1.3 {R} .13 4 ' + ' '.join('%f %f' % l for l in LEGS))
        for n, x, e, z in (('arm', -1.6, (.4, 0, 1.3), .3), ('leg', -.2, (1.2, 1.3, 1.9), .35), ('pig', 1.6, (1.5, 0, 1.2), .36)):
            put(n, x if take == 'fast' else x + .4, LANE + (0 if n != 'pig' else .1), z, *e); out.append(f'fling {n} 0 0 0 0  0 0 0')
        v = FAST if take == 'fast' else SLOW; out.append(f'drive 0 2 {car_x(take, 2)} 0 0'); out.append(f'drive 2 6.3 {car_x(take, 2)} 0 {v}')
    open(T.WORK + '/limp.txt', 'w').write('\n'.join(out) + '\n')


def motion():
    M = {}; take = None
    for l in open(T.WORK + '/limp_motion.txt'):
        w = l.split()
        if w[0] == 'take': take = M.setdefault(w[1], {}); continue
        n, _, part = w[0].partition('.'); v = [float(x) for x in w[2:]]; f = take.setdefault(n, {}).setdefault(int(w[1]), [])
        f.append(v if n == 'car' else (v[:3], v[3:7]))
    return M


CUTS = [('throw', .1, 2.75), ('kick_arm', 2.15, 3.3), ('kick_leg', 2.15, 3.3), ('kick_pig', 2.15, 3.1), ('fast', 2.2, 4.0), ('slow', 2.3, 6.0)]


def frames(): return [(t, f) for t, a, b in CUTS for f in range(int(a * FPS), int(b * FPS))]


class Set:
    def __init__(s):
        yard(); s.man = cast.who('man'); s.things = dict(arm=Cut(s.man, 'arm', 'r', .42, 0, 8.0, .92), leg=Cut(cast.who('tallman'), 'leg', 'r', .38, 0, 5.0, .95), pig=Beast(T.WORK + '/pig.glb', 1.15))
        s.fig = rend.Fig(s.man); s.car, s.wheels, _ = car(); s.car.rotation_mode = 'QUATERNION'; c = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); link(c); bpy.context.scene.camera = c

    def load(s, said):
        for l in said.splitlines():
            w = l.split()
            if len(w) > 2 and w[1] == 'partOf': s.things[w[0]].part_of = [int(x) for x in w[2:]]

    def show(s, take, f, M):
        t = f / FPS; one = take[5:] if take.startswith('kick_') else None; m = M[take]
        for n in NAMES:
            on = one in (None, n) and not (take == 'throw' and t < dict(arm=0, leg=.4, pig=.85)[n]); s.things[n].show(on)
            if on: s.things[n].pose(m[n][min(f, max(m[n]))])
        for o in s.fig.o: o.hide_render = one is None
        s.car.location = (60, 0, 0)
        if one:
            s.fig.set(*F1.kicker(s.man, t - 2, one == 'pig')); x = np.mean([p[0][0] for p in m[one][min(f, max(m[one]))]]); k = F1.ease(x, [(.9, 0), (4.8, 2.4)]); F1.camera((.75 + k, -4.3, 1.0), (.95 + k, 0, .72), 34)
        elif take == 'throw': F1.camera((-.15, -4.0, 1.25), (-.15, .1, .42), 38)
        else:
            x, _, rise, pitch, roll, *lift = m['car'][f][0]; s.car.location = (x, 0, rise); s.car.rotation_quaternion = Quaternion((0, 1, 0), -pitch) @ Quaternion((1, 0, 0), roll)
            for w in s.wheels:
                i = min(range(4), key=lambda i: abs(LEGS[i][0] - w.location.x) + abs(LEGS[i][1] - w.location.y)); w.location.z = R + lift[i] - (rise + pitch * LEGS[i][0] + roll * LEGS[i][1]); w.rotation_euler = (0, x / R, 0)
            if take == 'fast': k = F1.ease(t, [(2.3, 0), (3.6, 1)]); F1.camera((-.3 + 2.6 * k, -6.6, 1.3), (-.5 + 3.2 * k, 0, .62), 33)
            else: k = F1.ease(t, [(2.4, 0), (5.8, 1)]); F1.camera((-1.2 + 3.4 * k, -4.6, .95), (-1.4 + 3.4 * k, -.5, .5), 34)


if __name__ == '__main__':
    W = sys.argv[sys.argv.index('--') + 1:]; bpy.ops.wm.read_factory_settings(use_empty=True); rend.sc = bpy.context.scene; S = Set(); said = T.WORK + '/limp_said.txt'
    if W[0] == 'prep':
        script(S.things, S.man); r = subprocess.run([T.WORK + '/film_sim', os.path.join(HERE, '../../data'), T.WORK + '/limp.txt', T.WORK + '/limp_motion.txt'], capture_output=True, text=True); open(said, 'w').write(r.stdout); print(r.stdout, r.stderr); W = ['shots'] + W[1:]
    S.load(open(said).read()); M = motion(); os.makedirs(T.WORK + '/limp', exist_ok=True)
    if W[0] == 'shots':
        F1.settings(*[int(x) for x in os.environ.get('LOOSE_SIZE', '832 468 8').split()])
        for w in W[1:]: take, f = w.split(':'); S.show(take, int(f), M); rend.sc = bpy.context.scene; rend.shot(f'{T.WORK}/limp_{take}_{int(f):03d}.jpg')
    else:
        F1.settings(); i, n = int(W[1]), int(W[2]); rend.sc = bpy.context.scene
        for k, (take, f) in enumerate(frames()):
            p = f'{T.WORK}/limp/{k:04d}.jpg'
            if k % n == i and not os.path.exists(p): S.show(take, f, M); rend.shot(p)
